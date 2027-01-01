<!-- Written by the framework's docs tool from its shared page spawning.md: edit that page and write it again, not this file. -->

# Spawning, owners and finding objects

The match's code makes and destroys the match's objects, the same on every machine. What it makes is in the match
from the end of the tick: every machine shows it from then on.

## An object for each player

When the host plays too, the match handles that player's join at the end of the first tick.
If a scene object increments `age` from zero every tick, its join handler already sees `1`.
A check for `age == 0` would skip the first player. For setup that should happen only once,
store a flag in the match and set it when you create the objects. A checkpoint keeps the flag
alongside those objects.

In Unity, the **Player Spawner** component does this without code: give it a player prefab and, if you like, spawn
points. In Godot, add a **PurrPlayerSpawner3D** node (**PurrPlayerSpawner2D** in a 2D game) to the main scene and drag
the player's `.tscn` into its **Player Scene**. Its **Spawn Points** can be `Marker3D` nodes. In Unreal, drag a **Purr
Player Spawner** into the level from **Place Actors > PurrNet Cheetah**. To do more than that, write your own.

Hear each player join, make their object, and give it to them. A player who comes back, or who joins a match loaded
from a checkpoint, may still have theirs ([A player who comes back](events.md#a-player-who-comes-back)), so look for it
first:

```csharp
public partial class Arena : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Player>(e.Player, out _)) return;   // they still have theirs

        var player = PlayerScene.Instantiate<Player>();  // 1. give it its type
        player.Position = new Vector3(Joined * 4f, 1f, 0f);   // 2. set it up: its place, its fields, its owner
        player.Number = Joined;
        player.GiveOwnership(e.Player);
        AddChild(player);                                // 3. add it
        Joined += 1;
    }
}
```

The build bakes the scene's nodes, colliders and Inspector values. Set the new node's initial values
between instantiating it and adding it. They override the Inspector values.
The root keeps the position and rotation saved in the packed scene. Setting only its position keeps
its rotation, and setting only its rotation keeps its position. When you add a simulated child to a
simulated parent and neither is a physics body, both values are local to that parent.
For example, a 2D stamp saved at (36, 22) with a rotation of 0.75 radians keeps that rotation
when you override only its position. If you override only the rotation, its local offset stays (36, 22).

When a packed scene spawns, a direct `SimulatedComponent` child shares the root's entity.
Leave an exported reference from the root to that component empty. If the child needs its own
entity (for example, a clue with separate visibility), make it a `SimulatedIdentity` on a Node3D
and reassign the exported field in the Inspector.

The scene is an `[Export] public PackedScene` field set in the Inspector, or named in the code by its path:
`GD.Load<PackedScene>("res://player.tscn")`. It's a value like any other: keep scenes in a
`PackedScene[]`, pass one to a method, pick one (`rare ? Rare : Usual`), or read another node's (`arena.PlayerScene`).

The path can also be worked out as the game runs, so items can be made by their ids with no list of scenes to keep:

```csharp
void Give(string id)
{
    var scene = GD.Load<PackedScene>($"res://items/{id}.tscn");
    if (scene == null) return; // no such item
    AddChild(scene.Instantiate<Item>());
}
```

The build finds the project's scenes for this: every one whose root is an `Item`, or a class that extends it. Each is loaded
the first time a match makes it. `Match.Scenes<Item>()` lists them all, in their paths' order, on every machine the same:

```csharp
void GiveAny()
{
    var scenes = Match.Scenes<Item>();
    AddChild(scenes[GD.RandRange(0, scenes.Count - 1)].Instantiate<Item>());
}
```

Plain C# can call it too, for a shop's list of items, where simulated code asks for scenes in one of these two ways.

The path is the scene's `res://` path; for any other, `GD.Load` gives null and the log names it. An export must have these
scenes: with a preset that exports only some, the export fails with an error that names those it leaves out.

Every way through the code after `Instantiate<T>()` adds the node, or frees it with `QueueFree()`, before anything waits
(PGC0003).

For the rest of its run, the code that made a node can use it as any other: its fields, its methods, its place, its body
(`crate.LinearVelocity = Vector3.Up;`) and the nodes in its exported fields (`tank.Gun.Ammo = 3;`). All of that is part of the
spawn. Its own `[On<Events.EarlySpawned>]` runs at the end of the tick, after those lines.

Where it goes is the line that adds it, as in Godot:

| Line | The new node's parent | Its `Position` is from |
|---|---|---|
| `AddChild(p)` | This node | This node |
| `AddSibling(p)` | This node's parent | The parent |
| `Course.AddChild(p)`, `Course` another simulated node | `Course` | `Course` |
| `Owner.AddChild(p)` | The root of the scene this node was placed in | That root |
| `Owner.AddSibling(p)` | That root's parent | The parent |
| `GetTree().CurrentScene.AddChild(p)` | None: the top of the match's scene | The world |
| `GetTree().Root.AddChild(p)` | None, and it [stays when the scene changes](scene-loads.md#keeping-an-object-across-loads) | The world |

Where the owner is the root of the match's own scene, `Owner.AddSibling(p)` puts `p` beside it, as `GetTree().Root.AddChild(p)` does,
and `p` stays when the scene changes.

The deferred forms mean the same, as the match adds nodes at the end of the tick either way: `CallDeferred(MethodName.AddChild, p)`,
`new Callable(this, MethodName.AddChild).CallDeferred(p)`, `Callable.From(() => AddChild(p)).CallDeferred()`. A node that has no owner
in the match, such as the root of a scene that code instantiates or a node of a scene whose root isn't simulated, has
`Owner.AddChild(p)` and `Owner.AddSibling(p)` put `p` at the top of the scene.

A node spawned under another moves with it. Under a physics body it doesn't: a body moves in the world, so the new node
stays at the top of the scene, where its `Position` put it. Inside a scene, what's under a plain `Node` goes along too,
which it doesn't in Godot: the build warns of it (PGD0092), and a `Node3D` or `Node2D` in its place does the same in both.

## Removing it when they leave

In the player's own script, every player object hears that a player left; the one they owned destroys itself:

```csharp
public partial class Player : SimulatedIdentity
{
    public int Number;

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        if (OwnerId == e.Player) QueueFree();
    }
}
```

`QueueFree()` destroys it at the end of the tick, on every machine. Another object is destroyed the same way through a
reference to it, as an entity you hold is. This machine's code (a HUD, a `[View]` method (or unmarked `_Process`)) doesn't destroy what the
match has: it sends a [command](commands.md) that does. For an explosion or a sound as it goes, hear its destroyed
event in a method marked `[On<T>, Local]` ([Events](events.md)).

The build refuses it at its line: `QueueFree()` in a `[View]` (PCS0553), in `_Process` or in a button's method (PCS0532).
A node your code made for itself, like a ghost that shows where a wall would go, is its own to free.

What this machine's code destroys all the same is made again in the next frame, as the match still has it: the last one
is gone with what your code had put on it.

`QueueFree()` is the same as the entity's `Destroy()`. `other.QueueFree()` destroys another simulated node, and
`Destroy(entity)` or `entity.Destroy()` an `Entity` you hold. In a `SimulatedComponent`, `QueueFree()` frees the component
alone, and the node it's on, its `GetParent()`, stays.

A destroyed node that you placed in the scene stays in Godot's tree, hidden, and its `_Process` still runs. Begin
`_Process` with `if (!Alive) return;`.

## Owners

Every simulated object can have an owner, one of the match's players. Input read in an object's tick is its owner's
(see [Input](input.md)); an object with no owner reads the host's. Its owner is also who may send its owner-only
commands ([Commands](commands.md)).

A player is the same player on every machine: the one a join or a leave names, an object's owner, a command's sender.
The match's code keeps one in a field and compares two; it doesn't count with one or make one, since what the network
calls a player is this machine's. This machine's code may read a player's number, to show "Player 2" or pick a color.
Whether this machine's player owns an object, `IsOwner`, is this machine's answer: read it in a `[View]` method (or unmarked `_Process`) and
plain code, and compare the owner with a player in the match's code.

```csharp
public partial class Round : SimulatedIdentity
{
    public PlayerID Seeker;                              // the player who seeks
    public bool HasSeeker;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (HasSeeker) return;
        Seeker = e.Player;
        HasSeeker = true;
    }
}
```

- `OwnerId` is the `PlayerID` who owns it, `default` for nobody. `GiveOwnership(player)` and `RemoveOwnership()`
  change it during the match, in the match's code.
- `IsOwner` says whether this machine's player owns it: read it in a `[View]`, an `[On<T>, Local]` or `_Process`. In
  the match's code it is refused (PCS0587): compare `OwnerId` with a player there.
- In the match's code, compare players and keep them (a field, a `Dictionary` key), and test for nobody with
  `== default`; `PlayerID.Id` is refused (PCS0586). For a number to count with (a seat, a color), keep a field of your
  own.
- Plain code (a HUD, a `[View]`, an `[On<T>, Local]`, `View(() => ...)`) reads a player's number, `player.Id`: 1 for
  the first player, 0 for nobody. `Badge.Text = IsOwner ? "You" : $"Player {OwnerId.Id}";` in a `[View]`.
- `[Simulate, With<Owner>]` runs a method only for objects a player owns.

### Its children get the owner too

An owner given to an object is given to the simulated objects under it as well, at any depth: a player's hands, their
weapon, the turret on their tank. It's the same whether you give it as you spawn the object or later. So a child's own
simulated code reads that player's input too, with nothing to write.

- Giving the parent another owner gives it to every child, also to one you had given to somebody else. To have one
  child differ, give it its own owner after the parent's.
- Taking the parent's owner away takes it from the children of that same player. A child of another player keeps theirs.
- What you put under an owned object **later** keeps the owner it has, or none, also when you spawn it there. Give it
  one when you do, as when a player picks up a weapon.
- A child gets an owner if it has simulated code of its own. One that is only a model or a collider needs none.

To give each child its own owner instead, turn it off for the whole game with
`[assembly: Settings(propagateOwnership = false)]` ([A game's settings](settings.md)).

### A player's own object

Get the node that stands for a player from the player. A command gets the one of whoever sent it:

```csharp
public partial class Player : SimulatedIdentity
{
    public int Coins = 100;
}
```

The shop then takes the buyer's coins:

```csharp
public partial class Shop : SimulatedIdentity
{
    public int Sold;

    [Command]
    public void Buy(int price, [Sender] Player buyer = null)   // a button calls shop.Buy(5)
    {
        if (buyer == null || buyer.Coins < price) return;
        buyer.Coins -= price;
        Sold++;
    }
}
```

| To get | Write | Where |
|---|---|---|
| Who sent a command | `[Sender] Player buyer = null` | A `[Command]`, last |
| A player's | `Match.TryGetPlayer<Player>(id, out var player)` | Anywhere |
| Everyone's, the oldest first | `Match.AllPlayers<Player>()` | Anywhere |
| This machine's | `Match.TryGetLocalPlayer<Player>(out var player)` | A `[View]`, an `[On<T>, Local]` or plain C# |

- There is nothing to register: it's the object of that class the player owns now. Give it to someone else, and it's
  theirs.
- A player with none gives `null` (or `false`): before their object is spawned, and after it's destroyed. Test it.
- If a player owns several of the class, you get the oldest, the same one on every machine.
- An object that is turned off still counts.

A player takes or hands back an object by sending a command: see [Commands](commands.md).

## Finding objects, and other objects' fields

`FindAll<T>()` gives every object of a class. A field of a simulated class's type names another object: read its
fields and call its methods through it, and test it first, as it may name nothing.

```csharp
public partial class Turret : SimulatedIdentity
{
    public float Reach = 8f;

    [Simulate]
    void Shoot()
    {
        Target target = null;
        float best = Reach;
        foreach (var t in FindAll<Target>())
        {
            float away = t.Position.DistanceTo(Position);
            if (away >= best) continue;
            best = away;
            target = t;
        }
        if (target != null) target.Hurt(1);             // another node's method
    }
}
```

This machine's code finds them too, to show them:

`Match.FindAll<Target>()` in `_Process` or a plain script.

### A node by its path

Simulated code finds a node of its own scene as any script does, with `GetNode<Door>("../Door")` or `GetNode<Door>("%Door")`. The
node needs no script: a `Marker3D` comes into the match for its place.

```csharp
public partial class Lever : SimulatedIdentity
{
    Door door;

    public override void _Ready() => door = GetNode<Door>("../Door");

    [Simulate]
    void Pull() => door.Open = Position.DistanceTo(GetNode<Node3D>("%Handle").GlobalPosition) < 1;
}
```

A node that code made isn't in the opened scene, so `GetNode<Door>("../Door")` finds nothing from it. Start from the scene's
root, with `GetTree().CurrentScene`:

```csharp
public partial class Visitor : SimulatedIdentity   // code makes it
{
    public Door Door;

    [On<Events.Spawned>]
    void Came() => Door = GetTree().CurrentScene.GetNode<Door>("Door");
}
```

- **Write the path there.** The build finds the node, so a path worked out as the game runs is an error. To choose one of several,
  hold them in a field: `[Export] public Door[] Doors;`.
- **A path that names nothing is an error of the build.** Where only some scenes have the node, use `GetNodeOrNull` and test it.
- **A path starts from the script's own node or from the scene's root**, not from another node (`Other.GetNode<Door>("Door")`).
- A `Label` or another node with no place isn't in the match. Use it in `_Process`, a `[View]` method or `View(() => ...)`.

Every simulated object is also an entity of the match, an `Entity`. A field of a simulated class's type
(`public Target Target;`) names another object, and is `null` once that is gone. Of an `Entity` kept in a field, ask
`world.Exists(target)`, with a `World world` parameter on the method. An entity is sent events (`target.Send(...)`),
destroyed (`entity.Destroy()`) and snapped (`entity.Snap()`, below).

A node's own is its `Entity`.

A reference to an object that is gone, or that was never set, names nothing. A read through it gives zeros, a change
through it does nothing and the match goes on. While you develop, the line logs an error once that names the reference.
Test it first, and it says nothing:

```csharp
if (Target == null) return;
Target.Hurt(1);
```

An object spawned in this tick passes that test in the code that spawned it. For other objects' code it's null until the
tick ends, as its values can't be read before.

## Changing the parent

An object can be put under another, and taken out again. The parent changes at the end of the tick. Where the code has
just made one of the two, that code finds the one under the other at once.

```csharp
public partial class Rider : SimulatedIdentity
{
    [Export] public Seat Seat;

    [On<Events.Spawned>]
    void Mount()
    {
        if (Seat == null) return;
        Reparent(Seat, false);                           // false: keep its place under the new parent
        Position = Vector3.Up;
    }
}
```

Without `false`, it keeps its place in the world instead; set its place under the parent only with `false`, as the
other is worked out when the tick ends. Taking it out again is the same call with no parent (`null`).

`GetParent()`, `GetParent<T>()`, `GetChildCount()`, `GetChild(i)` and `GetChild<T>(i)` read the result. Physics bodies
can't be reparented, nor put a node under one (PGC0007). Writing `Position` after `Reparent(p)` in the same block is
refused (PCS0589): write `Reparent(p, false)`.

## Teleporting

An object glides between ticks on screen. After moving one far away, call `Entity.Snap()`, and it appears there instead of
sliding across the level:

```csharp
public partial class Crate : SimulatedIdentity
{
    public Vector3 Home;

    [Simulate]
    void Fall()
    {
        if (Position.Y > -10f) return;
        Position = Home;
        Entity.Snap();
    }
}
```

Call it in the same tick as the move: a respawn, a portal, wrapping round the screen's edge. Another object is snapped
through a reference to it.

`other.Entity.Snap()`.
