---
title: Spawning, owners and finding objects
features: [entities-queries-refs, commands-ownership]
---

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

:::unreal
In the Purr Player Spawner's Details:

- **Player Class**: what each player gets, a simulated class or a Blueprint of one. They own it.
- **Spawn Points**: where players appear, in turn. Drag each mark in the level; they move with the spawner. With none,
  players appear at the level's Player Starts, and with none of those, at the spawner.
- **Despawn On Leave** (on): a player's Actor is destroyed when they leave. Turn it off to keep it for them until they
  come back.
:::

Hear each player join, make their object, and give it to them. A player who comes back, or who joins a match loaded
from a checkpoint, may still have theirs ([A player who comes back](events.md#a-player-who-comes-back)), so look for it
first:

```csharp unity
public class Arena : SimulatedIdentity
{
    public Player playerPrefab;                          // a prefab, set in the Inspector
    public int joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Player>(e.player, out _)) return;   // they still have theirs

        var player = Instantiate(playerPrefab, new Vector3(joined * 4, 1, 0), Quaternion.identity);
        player.number = joined;                          // its values: the lines right after Instantiate
        player.GiveOwnership(e.player);                  // its owner: their input steers it
        joined++;
    }
}
```

```gdscript godot project=spawn file=arena.gd
class_name Arena
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	for body: Player in Simulated.find_all(Player):
		if body.owner_id == player:
			return                                       # they still have theirs

	var p := player_scene.instantiate() as Player        # 1. give it its type
	p.position = Vector3(joined * 4.0, 1.0, 0.0)         # 2. set it up: its place, its fields, its owner
	p.number = joined
	p.give_ownership(player)
	add_child(p)                                         # 3. add it
	joined += 1
```

```csharp godot-csharp file=Arena.cs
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

```ts web
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Arena extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const body of Player.findAll())
            if (body.owner === e.player) return;         // they still have theirs

        Player.spawn({                                   // its fields, its place and its owner
            number: Arena.joined,
            position: new Vec3(Arena.joined * 4, 1, 0),
            owner: e.player,
        });
        Arena.joined += 1;
    }
}
```

```tscn godot support project=spawn file=player.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://player.gd" id="1"]
[sub_resource type="BoxMesh" id="m"]

[node name="Player" type="Node3D"]
script = ExtResource("1")

[node name="MeshInstance3D" type="MeshInstance3D" parent="."]
mesh = SubResource("m")
```

```tscn godot support project=spawn file=main.tscn
[gd_scene load_steps=4 format=3]

[ext_resource type="Script" path="res://arena.gd" id="1"]
[ext_resource type="PackedScene" path="res://player.tscn" id="2"]
[ext_resource type="Script" path="res://scoreboard.gd" id="3"]

[node name="Main" type="Node3D"]

[node name="Arena" type="Node3D" parent="."]
script = ExtResource("1")
player_scene = ExtResource("2")

[node name="Scoreboard" type="Node3D" parent="."]
script = ExtResource("3")
```

```cpp unreal file=Arena.h
UCLASS()
class AArena : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TSubclassOf<AHero> HeroClass;    // a C++ class or a Blueprint of one, set in Details
	UPROPERTY() int32 Joined = 0;

	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		for (AHero* Body : Match::FindAll<AHero>())
		{
			if (Body->OwnerId == Player) return;             // they still have theirs
		}

		AHero* Hero = Match::Spawn(HeroClass, FVector(Joined * 400, 0, 100));
		Hero->Number = Joined;                               // its values: the lines right after the Spawn
		Hero->GiveOwnership(Player);                         // its owner: their input steers it
		Joined++;
	}
};
```

:::unity
`Instantiate` takes a prefab set in the Inspector: a `GameObject` field, or one of a component on the prefab's root (`public
Player playerPrefab;`, `public PurrRigidbody puckPrefab;`), which gives back the new object's. For the rest of its run, the
code that made an object can use it as any other: its fields, its methods, its transform, its body and its children. All of
that is part of the spawn:

```csharp unity
public class Rink : SimulatedIdentity
{
    public GameObject puckPrefab;
    public PurrRigidbody puck;

    [On<Events.EarlySpawned>]
    void Begin()
    {
        var spawnedPuck = Instantiate(puckPrefab, transform.position, Quaternion.identity);
        puck = spawnedPuck.GetComponent<PurrRigidbody>();
        puck.isKinematic = true;
    }
}
```

Its `[On<Events.EarlySpawned>]` and `[On<Events.Spawned>]` methods run at the end of the tick, after those lines (Unity
runs `Awake` inside `Instantiate`, before them), so a field that they set still has the prefab's value until then.

An object of the match can't be copied: `Instantiate` of one is refused (PCS0523). Instantiate a prefab asset.

### Reusing a fixed number of projectiles

For a gallery with eight balls, place eight `Shot` objects in the scene and assign them to the gun's
`pool` in the Inspector. Give each a dynamic `PurrRigidbody2D` with **Simulated** off, gravity scale zero,
and a circle collider with a bouncy material. Give the gun to its player with `GiveOwnership`.
The gun checks the current state before reusing a shot. This read and write through a reference runs on
one thread (PCS0902), so a shot already taken this tick cannot be handed out twice.

```csharp unity allow=PCS0902
public class GalleryGun : SimulatedIdentity
{
    public Shot[] pool;
    public int ammo = 12;
    public int cooldown;

    void Fire(Vector2 origin, Vector2 velocity)
    {
        if (ammo <= 0 || cooldown > 0) return;
        for (int i = 0; i < pool.Length; i++)
        {
            var shot = pool[i];
            if (shot == null) continue;
            if (shot.active) continue;
            shot.Launch(origin, velocity);
            ammo--;
            cooldown = 6;
            return;
        }
        // All eight are busy. Leave ammo and cooldown alone.
    }

    [Simulate]
    void TickGun()
    {
        if (cooldown > 0) cooldown--;
        if (Input.GetKeyDown(KeyCode.Space)) Fire(Vector2.zero, Vector2.up * 10f);
    }
}
```

Each pooled shot tracks its own flight and hit count.

```csharp unity
public class Shot : SimulatedIdentity
{
    public bool active;
    public int hits;

    public void Launch(Vector2 origin, Vector2 velocity)
    {
        var body = GetComponent<PurrRigidbody2D>();
        body.simulated = true;
        body.position = origin;
        body.linearVelocity = velocity;
        hits = 0;
        active = true;
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        if (!active) return;
        hits++;
        if (hits >= 4) Recycle();
    }

    public void Recycle()
    {
        active = false;
        var body = GetComponent<PurrRigidbody2D>();
        body.linearVelocity = Vector2.zero;
        body.angularVelocity = 0f;
        body.simulated = false;
    }
}
```

Call `Recycle()` when a target scores or the shot expires, and on every shot at round reset. In a
`[View]` method, set the sprite's visibility from `active`. Disabling physics alone leaves the sprite visible.

To check a rebound, fire left at a vertical rail with room for the ball to bounce back. First wait for
`hits` to increase. Then allow further ticks for the body's `linearVelocity.x` to become positive before
recycling it. Give each wait a deadline. The [collision message](physics2d.md#touches) can be visible
before the new velocity, and its `relativeVelocity` describes the approach.
:::

:::godot godot-csharp
The build bakes the scene's nodes, colliders and Inspector values. Set the new node's initial values
between instantiating it and adding it. They override the Inspector values.
The root keeps the position and rotation saved in the packed scene. Setting only its position keeps
its rotation, and setting only its rotation keeps its position. When you add a simulated child to a
simulated parent and neither is a physics body, both values are local to that parent.
For example, a 2D stamp saved at (36, 22) with a rotation of 0.75 radians keeps that rotation
when you override only its position. If you override only the rotation, its local offset stays (36, 22).
:::

:::godot
A scene with nothing to set is added in one line: `add_child(crate_scene.instantiate() as Crate)`.

The scene is an `@export var crate_scene: PackedScene` set in the Inspector, or named by its path: `preload("res://crate.tscn")`.
The path can also be worked out as the game runs, so items can be made by their ids with no list of scenes to keep:

```gdscript
func give(id: String) -> void:
	var scene: PackedScene = load("res://items/%s.tscn" % id)
	if scene == null:
		return   # no such item
	add_child(scene.instantiate() as Item)
```

The build finds the project's scenes for this: every one whose root is an `Item`, or a class that extends it. Each is loaded
the first time a match makes it. `Simulated.scenes(Item)` lists them all, in their paths' order, on every machine the same:

```gdscript
func give_any() -> void:
	var scene: PackedScene = Simulated.scenes(Item).pick_random()
	add_child(scene.instantiate() as Item)
```

A view can call it too, for a shop's list of items, where simulated code asks for scenes in one of these two ways.

The path is the scene's `res://` path; for any other, `load` gives null and the log names it.
An export must have these scenes: with a preset that exports only some, the export fails with an error that names those it leaves out.

For the rest of its run, the code that made a node can use it as any other: its fields, its functions, its place, its body
(`p.linear_velocity = Vector3.UP`) and the nodes in its exported fields (`p.gun.ammo = 3`). All of that is part of the spawn.
Its own `#@on(early_spawned)` runs at the end of the tick, after those lines.
:::

:::godot-csharp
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
:::

:::godot
Where it goes is the line that adds it, as in Godot:

| Line | The new node's parent | Its `position` is from |
|---|---|---|
| `add_child(p)` | This node | This node |
| `add_sibling(p)` | This node's parent | The parent |
| `course.add_child(p)`, `course` another simulated node | `course` | `course` |
| `owner.add_child(p)` | The root of the scene this node was placed in | That root |
| `owner.add_sibling(p)` | That root's parent | The parent |
| `get_tree().current_scene.add_child(p)` | None: the top of the match's scene | The world |
| `get_tree().root.add_child(p)` | None, and it [stays when the scene changes](scene-loads.md#keeping-an-object-across-loads) | The world |

Where the owner is the root of the match's own scene, `owner.add_sibling(p)` puts `p` beside it, as `get_tree().root.add_child(p)` does,
and `p` stays when the scene changes.

The deferred forms mean the same, as the match adds nodes at the end of the tick either way: `add_child.call_deferred(p)`,
`call_deferred("add_child", p)`, `Callable(self, "add_child").call_deferred(p)`, `(func(): add_child(p)).call_deferred()`. A node
that has no owner in the match, such as the root of a scene that code instantiates or a node of a scene whose root isn't simulated,
has `owner.add_child(p)` and `owner.add_sibling(p)` put `p` at the top of the scene.

A node spawned under another moves with it. Under a physics body it doesn't: a body moves in the world, so the new node
stays at the top of the scene, where its `position` put it. Inside a scene, what's under a plain `Node` goes along too,
which it doesn't in Godot: the build warns of it (PGD0092), and a `Node3D` or `Node2D` in its place does the same in both.
:::

:::web
`spawn` takes the class's fields, `position`, `rotation`, `owner` and `parent`. Where the class has a
[constructor](scripts.md#constructors), it runs first with nothing given to it, and then the fields you name are set. One
that needs a value is made with `new Player(3)`. For the rest of its run, the code that
spawned an entity can use it as any other: its fields, its methods, its place and its body
(`puck.body.velocity = new Vec3(3, 0, 0)`). All of that is part of the spawn. Its own `@on(Events.EarlySpawned)` runs at the
end of the tick, after those lines.

### A class with a body

Name the class in a `defineEntity`, and `new` and `spawn` create that entity, with its body and its colliders:

```ts web project=bullet file=gun.ts
import { defineEntity, Match, Physics3D, simulate, Simulated, Vec3, type f32 } from "@purrnet/cheetah";

export class Bullet extends Simulated {
    constructor(at: Vec3 = Vec3.zero, public speed: f32 = 20) {
        super();
        this.position = at;
    }

    @simulate fly(body: Physics3D.Body) { body.velocity = new Vec3(this.speed, 0, 0); }
}

export const BulletEntity = defineEntity({
    bullet: Bullet,
    body: new Physics3D.Body({ gravityScale: 0 }),
    ball: new Physics3D.SphereCollider({ radius: 0.2 }),
});

export class Gun extends Simulated {
    @simulate shoot() {
        if (Match.tick % 30 === 0) new Bullet(this.position, 30);
    }
}
```

`Bullet.spawn({ position: at, speed: 30 })` and `BulletEntity.spawn({ position: at, bullet: { speed: 30 } })` create the same
entity. What the constructor sets, its position too, replaces what the `defineEntity` gives, and a field you name in `spawn`
is set last.

- **If two or more entities have the class**, spawn the one you mean, like `BulletEntity.spawn({ ... })`: `new Bullet()` is an
  error there (PTS0002).
- **A class that extends `Bullet`** has no body until a `defineEntity` names it too.
- **If the entity has other classes**, their constructors run first, with their default values. A value with no default is an
  error (PTS0002).
:::

:::unreal
`Match::Spawn` takes a `TSubclassOf` set in Details, or the C++ class itself (`Match::Spawn<ABullet>(At)`), where it goes and
how it's turned (`Match::Spawn<ABullet>(At, GetActorRotation())`), or an `FTransform`. A Blueprint graph spawns with
**Match Spawn**. A Blueprint's Details, and what a class's constructor sets, are what the Actor starts with.

For the rest of its run, the code that spawned an Actor can use it as any other: its fields, its methods, its place, its
owner, its body (`Puck->Body->SetPhysicsLinearVelocity(Aim * 1200)`) and its wheels, colliders and constraints. All of that
is part of the spawn. Its own `ON(EarlySpawned)` runs at the end of the tick, after those lines.
:::

## Removing it when they leave

In the player's own script, every player object hears that a player left; the one they owned destroys itself:

```csharp unity
public class Player : SimulatedIdentity
{
    public int number;

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        if (owner == e.player) Destroy(gameObject);
    }
}
```

```gdscript godot project=spawn file=player.gd
class_name Player
extends SimulatedIdentity

var number := 0


#@on(Simulated.player_left)
func _on_player_left(player: int) -> void:
	if owner_id == player:
		for board: Scoreboard in Simulated.find_all(Scoreboard):
			board.record_exit()
		queue_free()
```

```csharp godot-csharp file=Player.cs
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

```ts web file=player.ts
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

export class Player extends Simulated {
    number: i32 = 0;

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const player of Player.findAll()) {
            if (player.owner === e.player) player.destroy();
        }
    }
}
```

```cpp unreal file=Hero.h
UCLASS()
class AHero : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Number = 0;

	ON(PlayerLeft) void Leave(FPlayerID Player)
	{
		if (OwnerId == Player) Destroy();
	}
};
```

{{destroy}} destroys it at the end of the tick, on every machine. Another object is destroyed the same way through a
reference to it, as an entity you hold is. This machine's code (a HUD, a {{view-method}}) doesn't destroy what the
match has: it sends a [command](commands.md) that does. For an explosion or a sound as it goes, hear its destroyed
event in a {{local-handler}} ([Events](events.md)).

:::unity
The build refuses it at its line: `Destroy(gameObject)` in a `[View]` (PCS0553) or in a click's method (PCS0532).
:::

:::godot
The build refuses it at its line (PGD0099): `queue_free()` in `_process`, in a `Simulated.view` or in a button's function.
A node your code made for itself, like a ghost that shows where a wall would go, is its own to free.
:::

:::godot-csharp
The build refuses it at its line: `QueueFree()` in a `[View]` (PCS0553), in `_Process` or in a button's method (PCS0532).
A node your code made for itself, like a ghost that shows where a wall would go, is its own to free.
:::

What this machine's code destroys all the same is made again in the next frame, as the match still has it: the last one
is gone with what your code had put on it.

:::unity
A scene's own object is the exception. Unity can't make one again, so the Console warns of it and nothing shows it on
this machine from then on. A part destroyed inside a prefab's object is made again from the prefab, and fields that named
it name the new one.
:::

:::unreal
An Actor you placed in a level is made again from its class. What you set on it in Details and simulated code doesn't
read (a light's color, say) is the class's again.
:::

:::web
So is a model the page destroyed (`destroy()` or `dispose()`): your function makes another. A mesh given to
`sim.instances` can't be, since the page made it.
:::

:::unity
`Destroy(other.gameObject)` destroys another object, and `entity.Destroy()` an `Entity` you hold.
:::

:::godot
Put one `Scoreboard` in the main scene alongside `Arena` to count departures. The player updates it
before leaving. Keeping that counter separate lets `Arena` spawn a `Player` without `Player` having
to look up `Arena` in return. That cycle can [crash Godot 4.7.2 at exit](testing.md).

```gdscript godot project=spawn file=scoreboard.gd
class_name Scoreboard
extends SimulatedIdentity

var departures := 0


func record_exit() -> void:
	departures += 1
```

`other.queue_free()` destroys another simulated node. In a `SimulatedComponent`, `queue_free()` frees the component alone,
and the node it's on stays. A `player_joined` or `player_left` handler runs once for each node
of its script, and changes that node's own state, as `queue_free()` here ([Events](events.md#to-the-whole-match)).
:::

:::godot-csharp
`QueueFree()` is the same as the entity's `Destroy()`. `other.QueueFree()` destroys another simulated node, and
`Destroy(entity)` or `entity.Destroy()` an `Entity` you hold. In a `SimulatedComponent`, `QueueFree()` frees the component
alone, and the node it's on, its `GetParent()`, stays.

A destroyed node that you placed in the scene stays in Godot's tree, hidden, and its `_Process` still runs. Begin
`_Process` with `if (!Alive) return;`.
:::

:::web
`other.destroy()` destroys another object.
:::

:::unreal
`Other->Destroy()` destroys another Actor. What's [attached](#changing-the-parent) to one that's destroyed stays where it
is, as in Unreal. `SetLifeSpan(3)` and a class's **Initial Life Span** end an Actor in the match's time.

An Actor that physics or its character movement takes below the level's **Kill Z** (World Settings) is destroyed too. What
nothing moves stays. Override `FellOutOfWorld` for something else, like putting it back up:

```cpp
virtual void FellOutOfWorld(const UDamageType& Type) override
{
	SetActorLocation(Start);
}
```

A player whose pawn fell is still in the match, with no pawn until your code spawns one.
:::

## Owners

Every simulated object can have an owner, one of the match's players. Input read in an object's tick is its owner's
(see [Input](input.md)); an object with no owner reads the host's. Its owner is also who may send its owner-only
commands ([Commands](commands.md)).

A player is the same player on every machine: the one a join or a leave names, an object's owner, a command's sender.
The match's code keeps one in a field and compares two; it doesn't count with one or make one, since what the network
calls a player is this machine's. This machine's code may read a player's number, to show "Player 2" or pick a color.
Whether this machine's player owns an object, {{is-owner}}, is this machine's answer: read it in a {{view-method}} and
plain code, and compare the owner with a player in the match's code.

```csharp unity
using PurrNet;

public class Round : SimulatedIdentity
{
    public PlayerID seeker;                              // the player who seeks
    public bool hasSeeker;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (hasSeeker) return;
        seeker = e.player;
        hasSeeker = true;
    }
}
```

```gdscript godot file=round.gd
class_name Round
extends SimulatedIdentity

var seeker: int                                          # the player who seeks
var has_seeker := false


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	if not has_seeker:
		seeker = player
		has_seeker = true
```

```csharp godot-csharp file=Round.cs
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

```ts web file=round.ts
import { Events, noPlayer, on, Simulated, type PlayerID } from "@purrnet/cheetah";

export class Round extends Simulated {
    static seeker: PlayerID = noPlayer;                  // the player who seeks
    static hasSeeker = false;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        if (Round.hasSeeker) return;
        Round.seeker = e.player;
        Round.hasSeeker = true;
    }
}
```

```cpp unreal
UCLASS()
class ARound : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Seeker;                            // the player who seeks
	UPROPERTY() bool bHasSeeker = false;

	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		if (bHasSeeker) return;
		Seeker = Player;
		bHasSeeker = true;
	}
};
```

:::unity
- `owner` is the `PlayerID` who owns it, `default` for nobody. `GiveOwnership(player)` and `RemoveOwnership()` change
  it during the match, in the match's code.
- `isOwner` says whether this machine's player owns it: read it in a `[View]`, an `[On<T>, Local]` or plain C#. In the
  match's code it is refused (PCS0587), since every machine runs that code: compare `owner` with a player there.
- Write `using PurrNet;` for `PlayerID` in both setups. Cheetah supplies the type in standalone projects and
  uses PurrNet Lion's own type when it's installed. Match code can store and compare players. Read `sender.id` only in
  a view or plain C# (PCS0586). For a seat or a color, keep a field of your own.
- `[Simulate, With<Owner>]` runs a method only for objects a player owns.
:::

:::godot
- `owner_id` is the player who owns it, the same on every machine. `is_owner` says whether this machine's player does:
  it is for views and `_process`.
- In the match's code, compare players (`owner_id`, a field that holds one) with `==` and `!=`. A player isn't a number
  to count with: for a seat or a color, keep a field of your own, `var slot: int`.
- Plain scripts read `owner_id` and fields holding a player as integers starting at 1. **0 means nobody.**
  For example, assigning the player from `player_joined` to `second` makes it a player field even if you
  declared it as an `int`. Initialize it with `var second := 0` and wait for `board.second != 0` in a test.
  A negative value such as `-1` also means nobody in the simulation and reads back as 0, so
  `board.second != -1` can pass before the guest arrives.
- After `give_ownership(player)`, `owner_id` reads the new owner at once in the code that gave it, and in the rest of
  the match from the end of the tick. After `remove_ownership()` it reads the previous owner until the tick ends. To
  give a player both an explorer and a compass that isn't its child, call `explorer.give_ownership(player)` and
  `compass.give_ownership(player)` with the same argument.
:::

:::godot-csharp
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
:::

:::web
- `owner` is the `PlayerID` who owns it, `noPlayer` for nobody. `giveOwnership(player)` and `removeOwnership()`
  change it during the match, in the match's code.
- `isOwner` tells you whether this machine's player owns the object. You can read it on the page,
  including in an instance `@local` event handler with or without `@verified`. In the simulation,
  compare `this.owner` with the command sender to check who may act.
:::

:::unreal
- `OwnerId` is the `FPlayerID` who owns it, `FPlayerID()` for nobody. `GiveOwnership(Player)` and `RemoveOwnership()` change
  it from the match's code.
- `IsOwner()` says whether this machine's player owns it, for `Tick`, a widget and any other code of yours.
- `OwnerId.Number` is the player's number, for this machine's code.

A Blueprint reads **Owner Id** and **Is Owner**, and gives an Actor with **Give Ownership**.
:::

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

:::unity
To give each child its own owner instead, turn off **Project Settings > PurrNet Cheetah > Match > Propagate ownership**,
or write `[assembly: Settings(propagateOwnership = false)]` ([A game's settings](settings.md)).
:::

:::godot-csharp
To give each child its own owner instead, turn it off for the whole game with
`[assembly: Settings(propagateOwnership = false)]` ([A game's settings](settings.md)).
:::

:::godot
To give each child its own owner instead, turn off **Project Settings > Cheetah > Propagate Ownership**
([A game's settings](settings.md)).
:::

:::unreal
Children here are the Actors [attached](#changing-the-parent) to it. To give each one its own owner instead, turn off
**Project Settings > Plugins > PurrNet Cheetah > Propagate Ownership** ([A game's settings](settings.md)).
:::

:::web
To give each child its own owner instead, set `purr({ propagateOwnership: false })` in `vite.config.ts`
([A game's settings](settings.md)).
:::

### A player's own object

:::unity
Give the object that stands for a player the base `SimulatedPlayerIdentity<T>`, and you can get it from the player. A
command gets the one of whoever sent it:

```csharp unity project=wallet
public class Player : SimulatedPlayerIdentity<Player>
{
    public int coins = 100;
}
```

The shop then takes the buyer's coins:

```csharp unity project=wallet
public class Shop : SimulatedIdentity
{
    public int sold;

    [Command]
    public void Buy(int price, [Sender] Player buyer = null)   // a button calls shop.Buy(5)
    {
        if (buyer == null || buyer.coins < price) return;
        buyer.coins -= price;
        sold++;
    }
}
```

| To get | Write | Where |
|---|---|---|
| Who sent a command | `[Sender] Player buyer = null` | A `[Command]`, last |
| A player's | `Player.TryGetPlayer(id, out var player)` | Anywhere |
| Everyone's, the oldest first | `Player.allPlayers` | Anywhere |
| This machine's | `Player.TryGetLocal(out var player)` | A `[View]`, an `[On<T>, Local]` or plain C# |

For a class with another base, write `Match.TryGetPlayer<Mover>(id, out var mover)`, `Match.AllPlayers<Mover>()` and
`Match.TryGetLocalPlayer<Mover>(out var mover)`. `[Sender]` takes any simulated class.
:::

:::godot-csharp
Get the node that stands for a player from the player. A command gets the one of whoever sent it:

```csharp godot-csharp project=wallet file=Player.cs
public partial class Player : SimulatedIdentity
{
    public int Coins = 100;
}
```

The shop then takes the buyer's coins:

```csharp godot-csharp project=wallet file=Shop.cs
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
:::

:::unity godot-csharp
- There is nothing to register: it's the object of that class the player owns now. Give it to someone else, and it's
  theirs.
- A player with none gives `null` (or `false`): before their object is spawned, and after it's destroyed. Test it.
- If a player owns several of the class, you get the oldest, the same one on every machine.
- An object that is turned off still counts.
:::

:::godot
To get the node that stands for a player, look through its class for the one whose `owner_id` is that player:

```gdscript godot project=wallet file=wallet_player.gd
class_name WalletPlayer
extends SimulatedIdentity

var coins := 100
```

The shop then takes the buyer's coins:

```gdscript godot project=wallet file=shop.gd
class_name Shop
extends SimulatedIdentity

var sold := 0


#@command @sender
func buy(sender: int, price: int) -> void:
	for buyer: WalletPlayer in Simulated.find_all(WalletPlayer):
		if buyer.owner_id != sender:
			continue
		if buyer.coins >= price:
			buyer.coins -= price
			sold += 1
		return
```
:::

:::web
To get the object that stands for a player, look through its class for the one whose `owner` is that player:

```ts web project=wallet file=player.ts
import { Simulated, type i32 } from "@purrnet/cheetah";

export class Player extends Simulated {
    coins: i32 = 100;
}
```

The shop then takes the buyer's coins:

```ts web project=wallet file=shop.ts
import { command, Simulated, type i32, type Sender } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Shop extends Simulated {
    sold: i32 = 0;

    @command buy(price: i32, sender?: Sender) {
        for (const buyer of Player.findAll()) {
            if (buyer.owner !== sender) continue;
            if (buyer.coins >= price) {
                buyer.coins -= price;
                this.sold += 1;
            }
            return;
        }
    }
}
```
:::

:::unreal
To get the Actor that stands for a player, look through its class for the one whose `OwnerId` is that player:

```cpp unreal project=wallet file=WalletPlayer.h
UCLASS()
class AWalletPlayer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Coins = 100;
};
```

The shop then takes the buyer's coins:

```cpp unreal project=wallet file=Shop.h
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "WalletPlayer.h"
#include "Shop.generated.h"

UCLASS()
class AShop : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Sold = 0;

	COMMAND(WithSender) void Buy(FPlayerID Sender, int32 Price)
	{
		for (AWalletPlayer* Buyer : Match::FindAll<AWalletPlayer>())
		{
			if (Buyer->OwnerId != Sender) continue;
			if (Buyer->Coins >= Price)
			{
				Buyer->Coins -= Price;
				Sold++;
			}
			return;
		}
	}
};
```
:::

A player takes or hands back an object by sending a command: see [Commands](commands.md).

## Finding objects, and other objects' fields

{{find-all}} gives every object of a class. A field of a simulated class's type names another object: read its
fields and call its methods through it, and test it first, as it may name nothing.

```csharp unity
public class Turret : SimulatedIdentity
{
    public float reach = 8;

    [Simulate]
    void Shoot()
    {
        Target target = null;
        float best = reach;
        foreach (var t in FindAll<Target>())
        {
            float away = Vector3.Distance(t.transform.localPosition, transform.localPosition);
            if (away >= best) continue;
            best = away;
            target = t;
        }
        if (target != null) target.Hurt(1);             // another object's method
    }
}
```

```csharp unity support file=Target.cs
public class Target : SimulatedIdentity
{
    public int hp = 10;

    public void Hurt(int amount) => hp -= amount;
}
```

```gdscript godot file=turret.gd
class_name Turret
extends SimulatedIdentity

var reach := 8.0


#@simulate
func _shoot(_delta: float) -> void:
	var target: Target = null
	var best := reach
	for t: Target in Simulated.find_all(Target):
		var away := t.position.distance_to(position)
		if away >= best:
			continue
		best = away
		target = t
	if target != null:
		target.hurt(1)                                   # another node's function
```

```gdscript godot support file=target.gd
class_name Target
extends SimulatedIdentity

var hp := 10


func hurt(amount: int) -> void:
	hp -= amount
```

```csharp godot-csharp file=Turret.cs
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

```csharp godot-csharp support file=Target.cs
public partial class Target : SimulatedIdentity
{
    public int Hp = 10;

    public void Hurt(int amount) => Hp -= amount;
}
```

```ts web file=turret.ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Target extends Simulated {
    hp: i32 = 10;

    hurt(amount: i32) { this.hp -= amount; }
}

export class Turret extends Simulated {
    reach = 8;

    @simulate shoot() {
        let target: Target | null = null;
        let best = this.reach;
        for (const t of Target.findAll()) {
            const away = t.position.distance(this.position);
            if (away >= best) continue;
            best = away;
            target = t;
        }
        if (target !== null) target.hurt(1);             // another object's method
    }
}
```

```cpp unreal
UCLASS()
class ATarget : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Hp = 3;

	void Hurt(int32 By)
	{
		Hp -= By;
		if (Hp <= 0) Destroy();
	}
};

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Reach = 800;

	SIMULATE() void Shoot()
	{
		ATarget* Target = nullptr;
		float Best = Reach;
		for (ATarget* T : Match::FindAll<ATarget>())
		{
			const float Away = FVector::Dist(T->GetActorLocation(), GetActorLocation());
			if (Away >= Best) continue;
			Best = Away;
			Target = T;
		}
		if (Target) Target->Hurt(1);                         // another Actor's method
	}
};
```

This machine's code finds them too, to show them:

:::unity
In plain C#, find active Unity objects by their simulated class:

```csharp unity fragment
var targets = UnityEngine.Object.FindObjectsByType<Target>(FindObjectsSortMode.None);
```

On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with it is deprecated there and
gives a warning.

This searches the objects on this machine. In plain C#, `Match.FindAll<T>()` reads component structs such as
`struct Bullet : IComponent`. Use `FindAll<Target>()` in simulated code to query the match.
:::

:::godot
`Simulated.find_all(Target)` in a HUD's `_process`.

The order can differ from the scene tree. To fill the lowest free seat, compare a seat number on each
free object instead of taking the first one you find.

Walk it with a typed `for` (`for t: Target in Simulated.find_all(Target):`), in the match's code and in `_process`.
`size()` counts them and `is_empty()` says there are none. To keep some of them, put them in a typed array
(`var winners: Array[Target] = []`) inside the loop.
:::

:::godot-csharp
`Match.FindAll<Target>()` in `_Process` or a plain script.
:::

:::unreal
In a widget, a HUD or `Tick`, `TActorIterator<ATarget>` and `UGameplayStatics::GetAllActorsOfClass` find them, as any other
Actors of the level.

Simulated code has Unreal's names too, in C++ and as Blueprint nodes: `TActorIterator`, `TActorRange`, `GetActorOfClass`,
`GetAllActorsOfClass`, `GetAllActorsWithTag` and `GetAllActorsOfClassWithTag`. They find what's in the match, in the match's
order, the same on every machine. An Actor's tags are asked, given and taken as anywhere in Unreal:

```cpp unreal file=Torch.h
UCLASS()
class ATorch : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lit = 0;

	SIMULATE() void Spread()
	{
		TArray<AActor*> Dry;
		UGameplayStatics::GetAllActorsWithTag(this, TEXT("Dry"), Dry);
		for (AActor* One : Dry)
		{
			if (FVector::Dist(One->GetActorLocation(), GetActorLocation()) > 300) continue;
			One->Tags.Remove(TEXT("Dry"));
			One->Tags.AddUnique(TEXT("Burning"));          // on every machine, and in each one's Unreal
			Lit++;
		}
	}
};
```

The tags set in Details and in a class's constructor are there from the start. A tag your simulated code names costs one byte an
Actor. One it works out (`FName(*Text)`), or a loop over `Tags`, gives each simulated Actor its whole list of names, which is
slower to ask. An Actor that isn't simulated and that no simulated one points at is in no match, so no tag finds it there; the build warns of one with a tag that
simulated code asks for. In `Tick`, code of yours may give an Actor any tag simulated code doesn't name.
:::

:::godot
### A node by its path

Simulated code finds a node of its own scene as any script does, with `$Door`, `%Door` or `get_node("../Door")`. The node needs
no script: a `Marker3D` comes into the match for its place.

```gdscript godot file=lever.gd
class_name Lever
extends SimulatedIdentity

@onready var door: Door = $"../Door"
@onready var handle: Marker3D = %Handle


#@simulate
func _pull(_delta: float) -> void:
	door.open = position.distance_to(handle.global_position) < 1.0
```

```gdscript godot support file=door.gd
class_name Door
extends SimulatedIdentity

var open := false
```

A node that code made isn't in the opened scene, so `$"../Door"` finds nothing from it. Start from the scene's root, with
`get_tree().current_scene`:

```gdscript godot file=visitor.gd
class_name Visitor   # code makes it
extends SimulatedIdentity

var door: Door


#@on(spawned)
func _came() -> void:
	door = get_tree().current_scene.get_node("Door") as Door
```

- **Write the path there.** The build finds the node, so a path worked out as the game runs is an error. To choose one of several,
  hold them in a field: `@onready var doors: Array[Door] = [$Door1, $Door2]`.
- **A path that names nothing is an error of the build.** Where only some scenes have the node, use `get_node_or_null` and test it.
- **A path starts from the script's own node or from the scene's root**, not from another node (`other.get_node("Door")`).
- A `Label` or another node with no place isn't in the match. Use it in `_process` or `Simulated.view(func(): ...)`.
:::

:::godot-csharp
### A node by its path

Simulated code finds a node of its own scene as any script does, with `GetNode<Door>("../Door")` or `GetNode<Door>("%Door")`. The
node needs no script: a `Marker3D` comes into the match for its place.

```csharp godot-csharp file=Lever.cs
public partial class Lever : SimulatedIdentity
{
    Door door;

    public override void _Ready() => door = GetNode<Door>("../Door");

    [Simulate]
    void Pull() => door.Open = Position.DistanceTo(GetNode<Node3D>("%Handle").GlobalPosition) < 1;
}
```

```csharp godot-csharp support file=Door.cs
public partial class Door : SimulatedIdentity
{
    public bool Open;
}
```

A node that code made isn't in the opened scene, so `GetNode<Door>("../Door")` finds nothing from it. Start from the scene's
root, with `GetTree().CurrentScene`:

```csharp godot-csharp file=Visitor.cs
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
:::

:::unity
Every simulated object is also an entity of the match, an `Entity`. A field of a simulated class's type
(`public Target target;`) names another object and reads better, but an `Entity` kept in a field does the same: it
stays valid after the object is gone, and tests as gone. An entity is sent events (`target.Send(...)`), destroyed
(`entity.Destroy()`) and snapped (`entity.Snap()`, below).
:::

:::godot-csharp
Every simulated object is also an entity of the match, an `Entity`. A field of a simulated class's type
(`public Target Target;`) names another object, and is `null` once that is gone. Of an `Entity` kept in a field, ask
`world.Exists(target)`, with a `World world` parameter on the method. An entity is sent events (`target.Send(...)`),
destroyed (`entity.Destroy()`) and snapped (`entity.Snap()`, below).
:::

:::unity
An object's own is its `entity`.
:::

:::godot-csharp
A node's own is its `Entity`.
:::

:::web
`sim.entities(Target)` on the page: the same object each frame while it lives.
:::

:::unreal
A `UPROPERTY` of a simulated class's type (`UPROPERTY() TObjectPtr<ATarget> Target;`) names another Actor on every machine.
It reads as `nullptr` once the Actor is gone, and `IsValid(Target)` is false. Any other pointer is this machine's.
:::

:::web
A field of a simulated class's type (`target: Target | null = null`) names another object. Once that is gone,
`this.target === null` is true in simulated code, and the page reads `null`.
:::

A reference to an object that is gone, or that was never set, names nothing. A read through it gives zeros, a change
through it does nothing and the match goes on. While you develop, the line logs an error once that names the reference.
Test it first, and it says nothing:

```csharp unity fragment
if (target == null) return;
target.Hurt(1);
```

```gdscript godot fragment
if not is_instance_valid(target): return
target.hurt(1)
```

```csharp godot-csharp fragment
if (Target == null) return;
Target.Hurt(1);
```

```ts web fragment
if (!this.target?.alive) return;
this.target.hurt(1);
```

```cpp unreal fragment
if (!IsValid(Target)) return;
Target->Hurt(1);
```

## Changing the parent

An object can be put under another, and taken out again. The parent changes at the end of the tick. Where the code has
just made one of the two, that code finds the one under the other at once.

```csharp unity
public class Rider : SimulatedIdentity
{
    public Seat seat;

    [On<Events.Spawned>]
    void Mount()
    {
        if (seat == null) return;
        transform.SetParent(seat.transform, false);      // false: keep its place under the new parent
        transform.localPosition = Vector3.up;
    }
}
```

```csharp unity support file=Seat.cs
public class Seat : SimulatedIdentity
{
    public int riders;
}
```

```gdscript godot file=rider.gd
class_name Rider
extends SimulatedIdentity

@export var seat: Seat


#@on(spawned)
func _mount() -> void:
	if seat == null:
		return
	reparent(seat, false)                                # false: keep its place under the new parent
	position = Vector3.UP
```

```gdscript godot support file=seat.gd
class_name Seat
extends SimulatedIdentity

var riders := 0
```

```csharp godot-csharp file=Rider.cs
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

```csharp godot-csharp support file=Seat.cs
public partial class Seat : SimulatedIdentity
{
    public int Riders;
}
```

```ts web
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Seat extends Simulated {
    riders: i32 = 0;
}

export class Rider extends Simulated {
    seat: Seat | null = null;

    @on(Events.Spawned) mount() {
        if (this.seat === null) return;
        this.setParent(this.seat, false);                // false: keep its place under the new parent
        this.localPosition = Vec3.up;
    }
}
```

```cpp unreal
UCLASS()
class ASeat : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Riders = 0;
};

UCLASS()
class ARider : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ASeat> Seat;

	ON(Spawned) void Mount()
	{
		if (!Seat) return;
		AttachToActor(Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorRelativeLocation(FVector(0, 0, 100));        // on the seat, from now on
	}
};
```

:::unity godot godot-csharp web
Without `false`, it keeps its place in the world instead; set its place under the parent only with `false`, as the
other is worked out when the tick ends. Taking it out again is the same call with no parent (`null`).
:::

:::unreal
`KeepWorldTransform` keeps its place in the level, `KeepRelativeTransform` takes the place it has for one on the other, and
the two `SnapToTarget` rules put it at the other's own. After an attach that keeps its place in the level, set that place
(`SetActorLocation`); after the rest, the one on the other (`SetActorRelativeLocation`): the line that couldn't work is an
error. `DetachFromActor(FDetachmentTransformRules::KeepWorldTransform)` takes it off again.

`GetAttachParentActor()`, `GetAttachedActors(Found)` and `IsAttachedTo(Other)` read the result, and
`GetRootComponent()->GetRelativeLocation()` where it is on the other. An Actor attached to another in the level is attached
in the match. One whose Purr Body simulates physics is carried by nothing, as in Unreal: call `SetSimulatePhysics(false)`
before you attach it. A socket is this machine's, so attach a mesh to one in `Tick`.
:::

:::unity
`transform.parent`, `transform.childCount`, `transform.GetChild(i)` and Unity's searches up and down read the result.
:::

:::godot
`reparent(null)` takes it out from under the simulated node it is under: it goes to the top of the scene, or back under
the plain node it started under. `get_parent()`, `get_child_count()` and `get_child(i)` read the result.
Physics bodies can't be reparented.
:::

:::godot-csharp
`GetParent()`, `GetParent<T>()`, `GetChildCount()`, `GetChild(i)` and `GetChild<T>(i)` read the result. Physics bodies
can't be reparented, nor put a node under one (PGC0007). Writing `Position` after `Reparent(p)` in the same block is
refused (PCS0589): write `Reparent(p, false)`.
:::

:::web
`this.parent` reads it, and `spawn({ parent, localPosition })` makes an object under another. A physics body can't be
a parent or a child (PTS0012), and writing `localPosition` after `setParent(p)` in the same block is refused (PTS0011):
write `setParent(p, false)`.
:::

## Teleporting

An object glides between ticks on screen. After moving one far away, call {{snap}}, and it appears there instead of
sliding across the level:

```csharp unity
public class Crate : SimulatedIdentity
{
    public Vector3 home;

    [Simulate]
    void Fall()
    {
        if (transform.localPosition.y > -10) return;
        transform.localPosition = home;
        entity.Snap();
    }
}
```

```gdscript godot file=crate.gd
class_name Crate
extends SimulatedIdentity

var home := Vector3.ZERO


#@simulate
func _fall(_delta: float) -> void:
	if position.y > -10.0:
		return
	position = home
	Simulated.snap(self)
```

```csharp godot-csharp file=Crate.cs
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

```ts web
import { simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Crate extends Simulated {
    home = Vec3.zero;

    @simulate fall() {
        if (this.position.y > -10) return;
        this.position = this.home;
        this.snap();
    }
}
```

```cpp unreal
UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Home = FVector::ZeroVector;

	SIMULATE() void Fall()
	{
		if (GetActorLocation().Z > -1000) return;
		TeleportTo(Home, GetActorRotation());
	}
};
```

:::unity godot godot-csharp web
Call it in the same tick as the move: a respawn, a portal, wrapping round the screen's edge. Another object is snapped
through a reference to it.
:::

:::unreal
Use it for a respawn, a portal, wrapping round the level's edge. `Other->TeleportTo(...)` moves another Actor, and the
moves that take one accept Unreal's own `ETeleportType::TeleportPhysics`
(`SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics)`). An Actor with a Purr Body arrives without pushing
what's between, and keeps its speed. What's attached to it and who stands on it arrive with it.
:::

:::unity
`other.entity.Snap()`.
:::

:::godot
`Simulated.snap(other)`, `other` another simulated node or a field that names one.
:::

:::godot-csharp
`other.Entity.Snap()`.
:::

:::web
`other.snap()`.
:::
