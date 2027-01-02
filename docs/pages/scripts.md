---
title: Simulated scripts
features: [simulated-classes, tick-scheduling, types-math-random, component-batches]
---

A script is part of the match when it is a {{simulated-class}}. Every machine runs the match's code the same way, on
the same ticks, with the same values: it is predicted, rolled back and checked every tick. Every other script (a HUD,
a camera, a sound) stays a plain script and runs on this machine alone.

```csharp unity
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

```gdscript godot file=enemy.gd
class_name Enemy
extends SimulatedIdentity

@export var speed := 2.0                                 # the match's, set in the Inspector
var hp := 3                                              # the match's: the same on every machine
var leader: Enemy                                        # another simulated node
static var rage := 1.0                                   # the match's, one for the whole match
var _flash := 0.0                                        # this machine's


#@on(spawned)   # once it, and what was made with it, is made
func _on_spawned() -> void:
	if leader != null:
		speed = leader.speed


#@simulate   # every tick, on every machine
func _move(delta: float) -> void:
	position += -basis.z * speed * rage * delta


func _process(delta: float) -> void:                     # Godot's, every frame, this machine
	_flash = maxf(0.0, _flash - delta)
```

```csharp godot-csharp file=Enemy.cs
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

```ts web file=enemy.ts
import { Events, local, Match, on, simulate, Simulated, Vec3, view, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Enemy extends Simulated {
    hp: i32 = 3;                                         // the match's: the same on every machine
    speed = 2;
    leader: Enemy | null = null;                         // another simulated object
    static rage = 1;                                     // the match's, one for the whole match
    @local flash = 0;                                    // this machine's

    @on(Events.Spawned) ready() {                        // once it, and what was made with it, is made
        if (this.leader !== null) this.speed = this.leader.speed;
    }

    @simulate move() {                                   // every tick, on every machine
        const step = this.speed * Enemy.rage * Match.deltaTime;
        this.position = this.position.add(this.rotation.rotate(Vec3.forward).scale(step));
    }

    @view show(model: Object3D) {                        // the page's, every frame, this machine
        this.flash = Math.max(0, this.flash - 0.016);
        model.visible = this.hp > 0;
    }
}
```

```cpp unreal
UCLASS()
class AEnemy : public ASimulatedActor                    // in place of AActor, in a level or spawned
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Hp = 3;                // the match's: the same on every machine
	UPROPERTY(EditAnywhere) float Speed = 200;           // the match's, set in Details
	UPROPERTY(EditAnywhere) TObjectPtr<AEnemy> Leader;   // another simulated Actor
	float Flash = 0;                                     // no UPROPERTY: this machine's
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Cry;  // one of Unreal's objects: this machine's

	ON(Spawned) void Ready()                             // once it, and what was made with it, is made
	{
		if (Leader) Speed = Leader->Speed;
	}

	SIMULATE() void Move()                               // every tick, on every machine
	{
		AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
	}

	virtual void Tick(float DeltaSeconds) override       // Unreal's, every frame, this machine
	{
		Super::Tick(DeltaSeconds);
		Flash = FMath::Max(0.f, Flash - DeltaSeconds);
	}
};
```

## Which class to extend

:::unity
Derive from `SimulatedIdentity` in place of `MonoBehaviour`, and put the script on a prefab or an object of a scene as
usual. Your colliders are the match's as you made them; a body the match moves is a `PurrRigidbody` (2D:
`PurrRigidbody2D`) beside your script, in place of Unity's `Rigidbody` (see [Physics](physics.md),
[2D physics](physics2d.md)).

### When C# reports an ambiguous name (CS0104)

In a test, editor script or HUD, put aliases above the class for the names you use. For example, to read
a log with `System.IO` and regular expressions while finding players, use these imports.

```csharp unity fragment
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
:::

:::unreal
Derive from `ASimulatedActor` in place of `AActor`, or from `USimulatedComponent` in place of `UActorComponent` for a part
several Actors share. Place the Actor in a level, spawn it from the match's code, or make a Blueprint of it for its mesh
and its values. A Blueprint can derive from **Simulated Actor** itself, with no C++: its **Simulated Tick** and other
simulated events run in the match, and every other graph is this machine's. Its variables may be of Structures and
Enumerations you made in the editor. What only Unreal has of one, as its texture or its sound, stays on this machine:
read it in **Event Tick** or a **(Local)** event.

The examples on these pages are headers with each method's body in the class, to read in one place. In your project a body
can go in the `.cpp` as usual. A header starts with its includes and ends them with its own generated one:

```cpp unreal fragment
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Enemy.generated.h"
```

Use a **Purr Body** component in place of Simulate Physics for a body the match moves (see [Physics](physics.md)).
:::

:::godot godot-csharp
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
:::

:::godot
Two more have no node of their own: `SimulatedSystem` (in place of `RefCounted`), code over many nodes (below), and `SimulatedEvents`, an autoload of signals the whole match hears
(see [Events](events.md)).
:::

:::web
Extend `Simulated`. Each class is an entity of the match, and the match's code makes one: `new Enemy(3)`, or
`Enemy.spawn({ ... })`, which says where it is too (see [Spawning](spawning.md)). The page can't make one. To give it a body
or a collider, name the class in a `defineEntity`, and both make it with them
([A class with a body](spawning.md#a-class-with-a-body)).

### Constructors

A class can have a constructor, and a field can start at what you work out. The match runs them as JavaScript does: the
class above first, then the fields in the order you wrote them, then the constructor's own lines.

```ts web project=constructors file=tank.ts
import { Events, on, Simulated, type f32, type i32 } from "@purrnet/cheetah";

export class Tank extends Simulated {
    hp: i32 = 10;
    most: i32 = this.hp * 2;                       // 20

    constructor(public speed: f32, armor: i32 = 0) {
        super();
        this.hp += armor;
    }
}

export class Garage extends Simulated {
    last: Tank | null = null;

    @on(Events.Started) static open() { new Garage(); }
    @on(Events.Spawned) begin() {
        this.last = new Tank(2.5, 5);              // hp 15, at once
    }
}
```

Every machine's match runs the constructor, and again after a rollback, so it makes nothing of the page's, such as a mesh or
a sound: [The match's and this machine's](#the-matchs-and-this-machines) shows where those are made.

### Getters, setters and `#` names

They work as in JavaScript, in a simulated class and in a class of your own that the match keeps:

```ts web project=getters file=boat.ts
import { Simulated, simulate, type f32 } from "@purrnet/cheetah";

export class Boat extends Simulated {
    #hull: f32 = 100;

    get hull(): f32 { return this.#hull; }
    set hull(value: f32) { this.#hull = Math.max(0, Math.min(100, value)); }
    get sinking(): boolean { return this.hull < 20; }

    @simulate leak() {
        if (this.sinking) this.hull -= 0.1;            // the getter, then the setter
    }
}
```

- The match keeps fields. A getter is worked out each time it's read, so `@onChanged` watches the field it reads.
- One that only gives a field's list, `Map` or object is that field: with `get items() { return this.#items; }`,
  `this.items.push(3)` changes `#items`.
- The page reads a getter as it reads a field: `boat.sinking`. One that changes the match, or uses what only the match has,
  is refused there (`PTS0007`, or `PWB0015` as it runs), and so is setting one: the page [sends a command](commands.md).
- Set one on a line of its own: `a = boat.hull = 5` is refused (`PTS0002`).
- A field and a getter of one name can't take each other's place in a derived class. Write `abstract get hull(): f32` above.

### Steering in Three.js

`Vec3.forward` points along +Z, `Vec3.up` along +Y and `Vec3.right` along +X. The Three.js
adapter copies the position and quaternion directly. `Quat.euler(x, y, z)` takes radians and rotates
around Z, then X, then Y. A positive quarter turn around Y, `Quat.euler(0, Math.PI / 2, 0)`,
turns forward toward +X.

`Quat.lookRotation(direction)` points local +Z along a nonzero direction. If a glider mesh has
its nose along -Z, turn that mesh half a turn around Y inside the model. Leave the root's
rotation to the adapter. To check the heading, compare `this.rotation.rotate(Vec3.forward)`
with the normalized flight direction before adding wind.

With +Y up, a camera looking along −Z shows +X on the right. A chase camera looking along +Z
shows +X on the left. For that chase view, subtract from the Y angle to steer right.
:::

## The match's and this machine's

- **The match's fields** are sent, rolled back and checked every tick, and are the same on every machine. Only the
  match's code changes them.
:::unity godot godot-csharp web
- **Statics** of a {{simulated-class}} are the match's too: one value for the whole match, which starts again at its
  first value when a match starts.
:::
- **A {{local-field}}** is this machine's: never sent, rolled back or checked. This machine's code reads and writes it.
- **This machine's code reads the match.** A plain script, the page or a {{view-method}} reads a simulated object's
  fields as this frame shows them, and changes nothing of the match: to change it, send a [command](commands.md). A
  floating-point field is read blended between the last tick and this one, as a moving object is shown gliding, so a
  timer going from 0.1 back to 60 reads the values between for a frame. What must show exactly goes in an integer
  field (whole seconds left), which isn't blended.

:::unity
- **A field of one of Unity's objects** (an `Animator`, a `Material`, an `AudioSource`, a `ParticleSystem`) is this
  machine's: the match never holds it. A field of a simulated script's type, a `GameObject` or a `Transform` set in the
  Inspector is the match's: it names that object.
- **A static only plain C# uses** stays plain C#'s, this machine's own.
- A plain script that writes a match field is refused (PCS0506): make the write a `[Command]`, or the field `[Local]`.
  One that calls a `[Simulate]`, `[On<T>]` or `[View]` method is refused (PCS0507): call a `[Command]`.
- `isOwner` is this machine's answer, read in a `[View]`, an `[On<T>, Local]` and plain C#, and refused in the match's
  code (PCS0587): compare `owner` with a player there (see [Spawning](spawning.md)).
:::

:::web
- **A field of one of the page's types** (a `THREE.Mesh`, a `Phaser.GameObjects.Sprite`, an `HTMLElement`, an
  `AudioBuffer`) is this machine's, with no `@local`: the match never holds it. So is a list, a `Map` or a `Set` of them,
  and one of a class of yours that extends one. Simulated code that uses it is refused (`PTS0002`), as is one in an event, an
  input or a type of your own that the match holds (`PTS0001`).
- **A renderer's vectors, quaternions and colors** are refused in a field with no `@local`. The match's are `Vec2`, `Vec3`
  and `Quat`.
- **What such a field holds is made by the page.** What belongs to the model is made with it, in `sim.models`, which has your
  scene at hand and takes the model away with its object. For anything else, `Events.Shown` comes as this machine starts
  showing the object, also for one that was there before it joined. What you make there, take away in both `Events.Hidden` (a
  rollback took the object back) and `Events.Destroyed`.

```ts web project=page-fields file=ship.ts
import { Events, local, on, simulate, Simulated, view, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Ship extends Simulated {
    hp: i32 = 3;                                         // the match's
    flag: Object3D | null = null;                        // this machine's, by its type
    engine: HTMLAudioElement | null = null;              // and this one

    @on(Events.Shown) @local shown() {                   // made, or there as this machine joined
        this.engine = new Audio("engine.ogg");
        this.engine.loop = true;
        void this.engine.play();
    }
    @on(Events.Hidden) @local hidden() { this.stop(); }  // a rollback took it back
    @on(Events.Destroyed) @local destroyed() { this.stop(); }
    private stop() { this.engine?.pause(); }

    @view show() {
        if (this.flag) this.flag.visible = this.hp > 1;
    }
}
```

The page, which makes the model and gives the ship its flag:

```ts web project=page-fields file=main.ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Ship } from "./ship.js";

const scene = new THREE.Scene();
const sim = await Simulation.load(game, { scene, start: true });
const hull = new THREE.BoxGeometry(1, 1, 3), cloth = new THREE.PlaneGeometry(1, 0.5), paint = new THREE.MeshStandardMaterial();

sim.models(Ship, ship => {                               // once for each ship, as this machine first shows it
    ship.flag = new THREE.Mesh(cloth, paint);
    ship.flag.position.y = 1;
    return new THREE.Mesh(hull, paint).add(ship.flag);
});
```
:::

:::unreal
- **`UPROPERTY` is what makes a field the match's**, as it is what Unreal's own replication sees. Simulated code that reads
  a member without one is refused, with what to write. A `UPROPERTY` of a type the match can't hold (a mesh, a sound, a
  widget) is this machine's.
- **An Actor set in Details** (`UPROPERTY(EditAnywhere) TObjectPtr<ATargetPoint> Muzzle`, a `TArray` of them, one in a
  `USTRUCT`) is the match's too. It needs no class of yours: a Target Point, a mesh dragged in or a `BP_Lamp` comes into the
  match because simulated code reads a `UPROPERTY` set to it, with its place, its tags and its collision. Simulated code
  moves it, attaches it and destroys it as any other Actor (`Muzzle->GetActorLocation()`). What else its class has is this
  machine's, and `Cast<ASimulatedActor>` of it is null.
- **An Actor's own component** (`UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Muzzle`, an arrow, a camera, a mesh)
  is in the match with its place where simulated code names it: `Muzzle->GetComponentLocation()`, or `Door->Muzzle` from
  another Actor. Simulated code moves it too, and what collides on it moves along
  ([A part that moves](physics.md#a-part-that-moves)). What it shows is this machine's.
- **An Actor only `Tick` and other plain code name** stays this machine's, as does one spawned by plain code: a command
  sent one is refused with an error in the Output Log.
- **Simulated code has no static variables.** What belongs to the whole match goes on one Actor of the level.
- `IsOwner()` is this machine's answer, read in `Tick`, an `ON(..., Local)` method and plain C++, and refused in the
  match's code: compare `OwnerId` with a player there (see [Spawning](spawning.md)).
- **`Tick`, `BeginPlay` and what they call only show the match.** One that writes a match field, moves the Actor or calls a
  `SIMULATE`, `ON` or `COMMAND` method is refused at its line: send a [command](commands.md).
:::

:::godot
- **A leading underscore says which is which**: `var _flash`, `static var _cache` and `@onready var _visual` are this
  machine's; every other field, typed, is the match's.
  A constant, a signal or a class inside the script can have one too: `const _SPARKS := preload("res://sparks.tscn")`,
  `signal _lid_moved`, `class _Popup extends Label:`.
- **A node dragged into a field in the Inspector** (`@export var goal: Goal`, `@export var doors: Array[Door]`) is the
  match's too. The node needs no script: a `Marker3D`, a `Node3D` or an `Area3D` comes into the match because the field is
  set to it, for its place (`@export var muzzle: Marker3D`, then `muzzle.global_position`). It goes with the simulated node
  or body it's under, and one that code moves is shown there. For a camera, a label or anything else this machine shows,
  start the field's name with `_`. Simulated code that names a field starting with `_` is refused (PGD0074). A node can be
  named by its path too, `@onready var door: Door = $"../Door"` ([A node by its path](spawning.md#a-node-by-its-path)).
- **One on a bone goes with the animation** where the match plays it, by a {{purr-animator}}
  ([Where a bone is](animator.md#where-a-bone-is)). What any other `AnimationPlayer` moves can't be such a node, and the
  build says so (PGD0106).
- **Simulated functions** are the ones with `#@simulate`, `#@on(...)` or `#@command` above them, and the helpers they
  call. A helper's name doesn't start with `_`.
:::

:::godot-csharp
- **A field of one of Godot's nodes** that isn't simulated (an `AnimationPlayer`, a `Label3D`, a `Control`) is this
  machine's: the match never holds it. A field of a simulated script's type (`[Export] public Door Other;`, `Door[]`),
  of a physics body's (`RigidBody3D`) or of a [car](cars.md)'s wheel's (`VehicleWheel3D[]`) is the match's: it names that
  node.
- **A `Marker3D` or a `Node3D` needs no script** (`[Export] public Marker3D Muzzle;`, then `Muzzle.GlobalPosition`): where
  simulated code reads the field, the node it's set to comes into the match for its place. It goes with the simulated node
  or body it's under, and one that code moves is shown there. For another kind of node, such as a `MeshInstance3D`, make
  the field a `Node3D`. One on a bone goes with the animation where the match plays it, by a {{purr-animator}}
  ([Where a bone is](animator.md#where-a-bone-is)). What any other `AnimationPlayer` moves can't be such a node, and the
  build says so (PGD0106).
- `IsOwner` is this machine's answer, refused in the match's code (PCS0587): compare `OwnerId` with a player there.
:::

:::godot godot-csharp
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
:::

:::godot
| Name | What it is |
|---|---|
| `owner_id` | The player who owns the node, or 0 for nobody ([Owners](spawning.md#owners)) |
| `is_owner` | Whether this machine's player owns it. For plain code and views |
| `alive` | For plain code and views. A destroyed node is hidden first because a correction can bring it back. In simulated code, `is_instance_valid(target)`, `target != null` and `if target:` say whether the node is still in the match |
| `entity` | Which of the match's entities the node shows. Empty until the match makes it |
| `give_ownership(player)`, `remove_ownership()` | Change the owner, in simulated code |
| `early_spawned`, `spawned`, `destroyed` | Signals: the node is made (before its first tick), is in the match, is gone |
| `shown`, `hidden` | Signals: this machine starts or stops showing it ([Hiding state from players](visibility.md)) |
| `joint_broke` | A signal of `SimulatedRigidBody3D`, `SimulatedAnimatableBody3D` and `SimulatedVehicleBody3D`: a joint on it broke ([Physics](physics.md#joints)) |

A `SimulatedComponent` has `owner_id`, `is_owner`, `alive` and `entity` too. As any node of Godot, it has the node it's on
as its `get_parent()`, and `queue_free()` in it frees the component alone: that node stays.
:::

:::godot-csharp
In a GDScript view or test, `player.get("IsOwner")` reads the C# boolean. `OwnerId` is a C# `PlayerID`
struct that Godot cannot pass as a Variant, so `player.get("OwnerId")` returns `null` even for an owned player.
To expose the number to GDScript, add these members to your C# player. After the view runs,
read `player.get("Seat")`. Godot integers are signed, so the cast preserves all 64 bits.

```csharp godot-csharp fragment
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
:::

## Every tick

A {{tick-method}} runs every tick, on every machine, for every object of its class. Name it as you like. Within a
class, methods run in the order they're written; say otherwise where it matters:

```csharp unity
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

```gdscript godot file=wolf.gd
class_name Wolf
extends SimulatedIdentity

var hunger := 0.0


#@simulate
func _move(delta: float) -> void:
	hunger += delta


#@simulate @after(_move)   # after another function of this script
func _bite(_delta: float) -> void:
	pass


#@simulate @after(Enemy)   # after Enemy's
func _chase(_delta: float) -> void:
	pass


#@simulate @before(Stages.TICK)   # before every other tick function
func _prep(_delta: float) -> void:
	pass


#@simulate @after(Stages.TICK)   # after every other tick function
func _clamp(_delta: float) -> void:
	pass


#@simulate @after(Stages.PHYSICS)   # after the physics step
func _land(_delta: float) -> void:
	pass


#@simulate @after(Stages.ANIMATION)   # after the animator step, before the physics
func _aim(_delta: float) -> void:
	pass
```

```csharp godot-csharp file=Wolf.cs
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

```ts web file=wolf.ts
import { after, before, Match, simulate, Simulated, Stages } from "@purrnet/cheetah";
import { Enemy } from "./enemy.js";

export class Wolf extends Simulated {
    hunger = 0;

    @simulate static plan() { }                             // once per tick, even with no wolves
    @simulate @after(() => Wolf.plan) move() { this.hunger += Match.deltaTime; }
    @simulate @after(() => Wolf.prototype.move) bite() { }   // after another method of this class
    @simulate @after(Enemy) chase() { }                      // after Enemy's methods
    @simulate @before(Stages.Tick) prep() { }                // before every other tick method
    @simulate @after(Stages.Tick) clamp() { }                // after every other tick method
    @simulate @after(Stages.Physics) land() { }              // after the physics step
}
```

```ts web support file=ball.ts
import { defineEntity, Physics3D } from "@purrnet/cheetah";

export const Ball = defineEntity({ body: new Physics3D.Body({ type: "dynamic" }) });
```

```cpp unreal
UCLASS()
class AWolf : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Hunger = 0;

	SIMULATE() void Move() { Hunger += Match::DeltaTime(); }
	SIMULATE(After = Move) void Bite() { }                 // after another method of this class
	SIMULATE(After = AEnemy::Move) void Chase() { }        // after every enemy's Move
	SIMULATE(Before = Stages::Tick) void Prep() { }        // before every other SIMULATE method
	SIMULATE(After = Stages::Tick) void Clamp() { }        // after every other SIMULATE method
	SIMULATE(After = Stages::Physics) void Land() { }      // after the physics step
	SIMULATE(After = Stages::Animation) void Aim() { }     // after the animator step, before the physics
};
```

A tick that changes a body or queries physics runs before the physics step. A tick that sets its animator runs
before the animator step. One that only reads its animator, or [where a bone is](animator.md#where-a-bone-is), runs after
it. One that [moves a bone](animator.md#move-a-bone) runs after it too, and before the physics step.
Ordering ticks against each other
keeps those defaults unless the order puts a tick on the other side of a step. One set to
run after every other tick runs after those that follow the physics step too. If it changes a body, it still
runs before that step, and skips the ticks after it.

:::web
`@after(Stages.Animation)` is after the animator step, in a game that has a {{purr-animator}}.
:::

:::unity godot-csharp
A simulated method can write another live simulated object's match fields through a reference.
For example, a crane can set `tool.Holder = this` and increment `tool.Grabs`. The compiler accounts
for those writes when it schedules work, so changing the worker count gives the same result.
If two cranes can reach one tool, check that it is still free before claiming it. If a particular crane
should win, encode that rule in the game. `After<Crane>` orders methods across classes, without choosing
which instance of a class goes first.
:::

:::web
### Once per tick for the whole match

A parameterless `@simulate static` method runs once per tick even if you never spawn its class.
Give it component parameters to run once for each entity with those components. A static field
can hold simulated values such as a `Vec3`, a player ID, a counter or a list.

```ts web file=weather.ts
import { Match, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Weather extends Simulated {
    static wind = Vec3.zero;
    static phase = 0;

    @simulate static updateWind() {
        const tau = Math.PI * 2;
        Weather.phase += tau * Match.deltaTime / 30;
        if (Weather.phase >= tau) Weather.phase -= tau;
        Weather.wind = Vec3.right.scale(Math.sin(Weather.phase));
    }
}
```

### Constants outside the class

Simulated code reads a constant from the top of a file, or one it imports, as TypeScript does:

```ts web file=waves.ts
import { Events, Match, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

const TURN = Math.PI * 2;
const RULES = { lives: 3, gem: { value: 5, sizes: [1, 1.5, 2] } };
const WAVES = [{ count: 3, name: "scouts" }, { count: 8, name: "raiders" }];

export class Waves extends Simulated {
    wave: i32 = 0;
    left: i32 = RULES.lives;
    angle = 0;
    banner = "";

    @on(Events.Started) static start() { Waves.spawn(); }

    @simulate next() {
        this.angle = (this.angle + Match.deltaTime) % TURN;
        this.banner = `${WAVES[this.wave]!.name}, ${RULES.gem.sizes[this.wave]}`;
    }
}
```

It can be a number, a text or a boolean worked out of other constants, a vector, an enum's member, or an
object or a list of those. The objects of a list have the same fields, so that the match can read it by a changing place.

- An object can be read by a key that changes too: `STATS[this.kind]`, of `const STATS = { rat: { hp: 3 }, orc: { hp: 9 } }`.
- What the page works out, like `const WIDTH = window.innerWidth;`, gives `PTS0003`. So does a constant that any
  line changes: a value that changes belongs in a field or a static field. The page can still change what the match doesn't
  read: `SETTINGS.volume` where the match reads only `SETTINGS.speed`.
- What the match reads can't change on the page either. Where a library tries, that line throws an error as it runs.
- A field can start at one, `current = WAVES[0]!`, and a method can return one, as long as nothing changes it. To
  change it, copy it: `{ ...WAVES[0]! }`.

Instance and static helpers called from simulated code can loop over `Enemy.findAll()`.
Count in the loop if you need the total. Keep `await` outside the loop. A match-wide event
can also have a static handler on this machine, such as `@on(Gust) @local static hear(e: Gust)`.
Add `@verified` to wait for confirmation. See [Events](events.md).
:::

The match's clock (its tick, the tick's length, pausing) is on `Match`: see
[The match clock, pausing and slow motion](time-scale.md).

:::godot
### Attributes

`#@simulate` is one of Cheetah's **attributes**: comments that start with `#@`, on the lines right above what they are for.
Several go on one line, with an `@` before each, or on lines of their own, and a comment of yours can follow them. The
script editor offers them as you type `#@`, and a misspelled one is an error as you save. A tick function takes the
tick's length, `delta`.

| Above a function | It runs |
|---|---|
| `#@simulate` | Every tick |
| `#@on(damaged)` | In the match, as a signal is emitted ([Events](events.md)) |
| `#@on(damaged) @local` | On this machine, as the signal is emitted. With `@verified` too, once the server confirmed it |
| `#@on_changed(hp)` | As a field changes, with `@local` and `@verified` as above ([Views](views.md#reacting-when-a-field-changes)) |
| `#@command @with_ownership`, `#@command @sender` | As a player's machine sends it: the owner's alone, or anyone's ([Commands](commands.md)) |
| `#@view_call` | On this machine, where simulated code calls it ([Views](views.md)) |

`@after(...)` and `@before(...)` order what the match runs. Above a field go `#@position` and `#@rotation`
([Smoothing](views.md)), `#@match_result` ([The result](match-result.md)) and those of an [input](input.md).

Write every simulated script with attributes. They replace the calls that scripts made in `_ready`, like
`Simulated.on(tick, _move)`. Those calls are obsolete: they still work, and each is a warning with the attribute to write
instead. **Project > Tools > Cheetah: Update Scripts** changes them all ([From 0.56 and older](upgrade.md#from-056-and-older)).

Two things are still calls in `_ready`:

- **What a plain script hears**, as a HUD or a camera has no attributes: `Simulated.local(target.hit, _flash)`
  ([Events](events.md#on-this-machine)). So is its console command ([Run a command on this machine](dev.md#run-a-command-on-this-machine)).
- **A function of the script it extends**, run for this class alone: `Simulated.on(damaged, _flinch)`.
:::

## When it is made, and destroyed

Two events start an object. The first comes as it is made; the second once everything made with it (the scene's
objects, a prefab's parts) has had its first, so another object it names is ready. Then the object ticks until it is
destroyed.

:::unity godot-csharp
| Moment | Mark |
|---|---|
| As it is made | `[On<Events.EarlySpawned>]` |
| Everything made with it is ready | `[On<Events.Spawned>]` |
| Destroyed | `[On<Events.Destroyed>]` |
:::

:::godot
| Moment | Mark |
|---|---|
| As it is made | `#@on(early_spawned)` |
| Everything made with it is ready | `#@on(spawned)` |
| Destroyed | `#@on(destroyed)` |

Use `early_spawned` to initialize the node's own fields. Read exported links to other scene nodes
in `spawned`, after the scene has wired them. For example, a puzzle can compute its grid position in
`early_spawned` and count the mirrors in an exported array in `spawned`.
:::

:::web
| Moment | Mark |
|---|---|
| As it is made | `@on(Events.EarlySpawned)` |
| Everything made with it is ready | `@on(Events.Spawned)` |
| Destroyed | `@on(Events.Destroyed)` |
:::

:::unreal
| Moment | Mark |
|---|---|
| Everything made with it is ready | `ON(Spawned)` |
| Destroyed | `ON(Destroyed)` |

`BeginPlay` and `EndPlay` stay Unreal's, on this machine: they run as its Actor appears, with the match's values already set,
and as it goes. The constructor sets what the class starts with, as for any Actor.

The match itself starting, before any player joins, is `ON(Spawned)` of an Actor of the level.
:::

:::unity
Unity's `Awake`, `Start`, `OnEnable`, `Update`, `OnDisable` and `OnDestroy` stay Unity's: unmarked, they are plain C#
on this machine, which read the match and change nothing of it. Marking one of them for the match is refused
(PCS0584), with the name to write instead, and your IDE's fix writes it:

```csharp unity fragment
[Simulate] void Update() { }                    // error: write [Simulate] void OnTick()
[On<Events.EarlySpawned>] void Awake() { }      // error: write [On<Events.EarlySpawned>] void OnEarlySpawned()
[On<Events.Spawned>] void Start() { }           // error: write [On<Events.Spawned>] void OnSpawned()
```

A simulated script has no constructor (PCS0503): set starting values on the fields, or in an `[On<Events.EarlySpawned>]`
method. Objects turned off and on have `Events.Enabled` and `Events.Disabled` (see [Turning objects off](active.md)).
:::

:::godot-csharp
Godot's `_Ready`, `_Process` and `_PhysicsProcess` stay Godot's: this machine's code, which reads the match and changes
nothing of it. Marking one of them `[Simulate]` or `[On<T>]` is refused (PGC0001): give the method a name of its own.
:::

:::godot
Godot's `_ready`, `_process` and `_physics_process` stay Godot's: this machine's code, which reads the match and changes
nothing of it. A function runs in the match only with a mark above it: a `_tick` or `_on_<signal>` with none is refused
(PGD0097).
:::

:::web
The match itself starting, before any player joins, is `@on(Events.Started)` on a static method:
`@on(Events.Started) static start() { ... }`.
:::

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

```csharp unity fragment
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

```gdscript godot fragment
func refill() -> void:
	gold = 100              # changes the match

func flash() -> void:
	_label.show()           # uses what only this machine has

#@simulate
func _step(_delta: float) -> void:
	refill()
	flash()                 # PGD0021: write Simulated.view(func(): flash())

func _process(_delta: float) -> void:
	refill()                # PGD0099: send a command

func _exit_tree() -> void:
	coins.clear()           # PGD0099

func buy() -> void:
	gold -= 5
	_label.show()           # buy does both: write Simulated.view(func(): _label.show())
```

```csharp godot-csharp fragment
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

```ts web fragment
refill() { this.gold = 100; }           // changes the match
flash() { this.glow = 1; }              // sets a @local field, which is the page's

@simulate step() {
    this.refill();
    this.flash();                       // PTS0007: write View(() => this.flash())
}

@view draw() { this.refill(); }         // PTS0007: draw runs on the page

buy() {
    this.gold -= 5;
    this.glow = 1;                      // PTS0003: buy does both. Write View(() => { this.glow = 1; })
}
```

```cpp unreal fragment
void APurse::Refill() { Gold = 100; }                   // changes the match
void APurse::Flash() { Glow->SetVisibility(true); }     // uses what only this machine has

void APurse::Step()                                     // SIMULATE()
{
	Refill();
	Flash();                                            // PUE0006: mark Flash VIEW_CALL()
}

void APurse::Tick(float DeltaTime) { Refill(); }        // PUE0006: Tick is this machine's
void APurse::EndPlay(const EEndPlayReason::Type Reason) { Coins.Empty(); }  // PUE0006: write it in an ON(Destroyed) method

void APurse::Buy()
{
	Gold -= 5;
	Glow->SetVisibility(true);                          // PUE0006: Buy does both. Move this line to a VIEW_CALL()
}
```

To change the match from this machine's code, send a [command](commands.md). What an object
does as it goes belongs in the method that hears it destroyed ([When it is made, and destroyed](#when-it-is-made-and-destroyed)).

:::unreal
A method of a member component's is called through it, `Health->Heal(1)`.
:::

:::web
A helper can sit inside the method that uses it, and reads that method's variables:

```ts web file=purse.ts
import { Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Purse extends Simulated {
    gold: i32 = 10;
    prices: i32[] = [3, 2, 9];

    @simulate shop() {
        const most = 5;
        const cheap = (price: i32) => price <= most && price <= this.gold;
        const buy = (price: i32) => { this.gold -= price; };
        this.prices.filter(cheap).forEach(buy);
    }
}
```

It can't set those variables: have it return the new value, `sum = add(sum, 1)`.
:::

:::unity godot-csharp
A helper can sit inside the method that uses it. It may use the class's fields and change the method's locals:

```csharp unity file=Purse.cs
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

```csharp godot-csharp file=Purse.cs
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
:::

:::godot
With `#@simulate` above it, `_move` runs in the match. Inside it, call
`advance(direction, delta)` as in [Your first game](getting-started.md). An `_advance` with no mark
is local: a leading `_` marks a function as this machine's, whatever it does. For PGD0021, rename both the
helper and its calls if it does simulation work. For display work, call it in a view: `Simulated.view(func(): _flash())`.

### Constants and grid cells

A simulation `const` holds one `int`, `float`, `bool`, `String`, `Vector2`, `Vector3`, `Vector4`,
`Vector2i`, `Vector3i`, `Quaternion` or `Color`, an array of one of those (`const STEPS: Array[int] = [3, 5, 8]`), or a dictionary
(`const COSTS: Dictionary[int, int] = {1: 50, 2: 75}`). An array of text and a dictionary go in a simulated node's or
component's script, not in a system's or an input's. Changing a constant gives PGD0031: change a copy
(`COSTS.duplicate()`), or make it a typed field. For a grid, keep the cell size constant and fill the field when the board spawns.

```gdscript godot file=board.gd project=grid
class_name Board
extends SimulatedIdentity2D

const CELL_SIZE := 32
var cells: Array[Vector2i] = []

#@on(spawned)
func _fill() -> void:
	cells.append(Vector2i(0, 0))
	cells.append(Vector2i(1, 0))
```

The field is mutable match state.
:::

## The types a field may have

:::unity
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
:::

:::godot
- `int`, `float`, `bool`, `String`, vectors (`Vector2`, `Vector3`, `Vector2i`, `Vector3i`), `Quaternion`, `Color`,
  `Rect2`, `Rect2i`, `AABB`, and their usual methods. `AABB.intersects_ray` and `intersects_segment` are refused
  (`PGD0022`): cast a [ray](physics.md) instead.
- Enums: `enum ZoneKind { SAFE, REPAIR = 2, HAZARD }`, as field types, dictionary keys and `match` arms.
  Use `ZoneKind` for a helper that takes or returns a zone. Where the signature says `int`, pass or return
  `int(ZoneKind.REPAIR)` to use its number.
- Other simulated nodes, `SimulatedIdentity` for one of any script.
- A `Resource` class of yours (see [Read-only data assets](scriptable-objects.md)).
- Data classes: a `class Slot:` written in a simulated script (see [Collections](collections.md)), with its functions
  (see [Logic that several scripts share](modules.md)).
- Typed arrays (`Array[Player]`), `Packed*Array`s and typed dictionaries (`Dictionary[String, int]`) of those (see
  [Collections](collections.md)). An untyped `Array` or `Dictionary` is refused (PGD0005, PGD0008).
- A player's number. A variable that holds a player has one number for nobody: 0, or a number below it that your scripts
  give it, as in `var seeker := -1`. Your scripts read that number in the match and in a view. A script that uses
  another one for the same variable, such as `seeker == 0`, is refused with what to write (PGD0135). `owner_id` is 0 for
  nobody.

An `int` and a `float` of the match have 32 bits, where Godot's have 64:

| You write | Godot | The match |
|---|---|---|
| `big * big` of 100000, `t += t` of 2000000000 | `10000000000`, `4000000000` | goes round to the other end past 2147483647: `1410065408`, `-294967296` |
| `3000000000`, `0xFFFFFFFF`, `1 << 40` | the number | refused (PGD0103): keep a big count in a `float`, or in smaller units |
| `9999999.0 + 0.6`, `float(16777217)` | exact | `10000000`, `16777216`: a `float` keeps about 7 digits |
| `INF` | past every number, and prints as `inf` | the largest `float`, `3.4028235e38`: `var far := INF`, `far == INF` |
| `a / b` and `a % b` of `int`s where `b` is 0 as it runs | an error, and the function stops | `0` |

A `Vector2`'s and a `Vector3`'s parts have 32 bits in Godot too.
:::

:::godot-csharp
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
:::

:::web
- `number` (a 32-bit float), `i32` for whole numbers, `boolean`, `string` (see [Text](text.md)) and enums.
- A type that says which values there are: `"idle" | "run"` and `keyof typeof SPEEDS` are a `string`, `-1 | 0 | 1` is an `i32`.
- `Vec2`, `Vec3` and `Quat`, which never change in place: each method gives a new one.
- `PlayerID`, and another simulated object (`Enemy | null`, or `Simulated | null` for one of any script).
- `T[]`, `Map<K, V>` and `Set<T>` of those (see [Collections](collections.md)).
- A small class of your own, with its methods: `brain = new Machine()` (see
  [Logic that several scripts share](modules.md)). A field of a base class holds any class under
  it (see [State machines](state-machines.md)).

A literal whole number beside an `i32` is an `i32`; `/` of two `i32`s gives a float, and a float goes into an `i32`
through `Math.floor`, `Math.ceil`, `Math.round` or `Math.trunc`, or `x | 0` and `~~x`. A constant whose numbers are all whole goes into one as it
is: `this.gold -= PRICES[this.item]`. `%` works on both, with JavaScript's sign: `-5 % 3` is `-2`, and `5.5 % 2` is `1.5`.

`Math` works, and so do Three.js's `THREE.MathUtils.clamp`, `lerp`, `damp`, `smoothstep`, `smootherstep`, `mapLinear`, `inverseLerp`,
`pingpong`, `euclideanModulo`, `degToRad` and `radToDeg`.

A function that only reads what an interface asks for takes any object that has it: with `interface Spot { x: number; y: number }`,
`distance(a: Spot, b: Spot)` takes `this`, another ship or `{ x: 0, y: 0 }`. One that changes `a` takes the class: `push(a: Ship)`.

A method or a getter needs no return type: `isDead() { return this.hp <= 0; }` has the one TypeScript works out. A number that
is whole each time goes into an `i32`.

Where the match's numbers aren't JavaScript's, which are all 64-bit floats:

| You write | JavaScript | The match |
|---|---|---|
| `i32`s past 2147483647: `big + big` of 2000000000 | `4000000000` | goes round to the other end: `-294967296` |
| `a % b` and `Math.trunc(a / b)` of `i32`s where `b` is 0 | `NaN`, `Infinity` | `0` |
| `x + y` of `f32`s 0.1 and 0.2 | `0.30000000000000004` | `0.3`: a 32-bit float keeps about 7 digits |
| `Math.max(x, y)`, `Math.min(x, y)` where one is `NaN` | `NaN` | the other one |
| `Infinity` | past every number, and shows as `Infinity` | the largest 32-bit float, `3.4028235e38`: `let far = Infinity`, `far === Infinity` |

A field, a parameter or a `type`'s field may have no value: `best?: i32`, `aim: Vec3 | null = null`,
`hit(by: i32 = 1)`. `this.target?.hp` is `undefined` where there is no target, and `??` says what it is then:
`this.target?.hp ?? 0`. A list's items and a `Map`'s values always have one.

The match keeps that a reference names nothing, and not whether you said it with `null` or `undefined`. Ask with the word your
lines set it to: `target: Enemy | null = null` with `=== null`, and `target?: Enemy` or `target!: Enemy` with `=== undefined`.
Where some lines use one and some the other, ask `== null`, which is both.
:::

:::unreal
- Numbers (`int32`, `float`, `uint8`, ...), `bool`, `FString` (see [Text](text.md)) and enums (`UENUM()`).
- `FVector`, `FVector2D`, `FRotator`, `FQuat`, `FIntVector`, `FLinearColor` and `FColor`, with their usual methods, and
  `FMath`'s functions. A `FVector` is rounded to 32-bit floats as it's kept in the match.
- `FPlayerID`, a player of the match (see [Spawning](spawning.md)).
- An Actor by a pointer: a simulated class, or `AActor`, `ATargetPoint` and any other for its place, tags and collision
  ([The match's and this machine's](#the-matchs-and-this-machines)). A simulated component by a pointer, a class to spawn by `TSubclassOf`, and a data asset (see [Read-only data assets](scriptable-objects.md)).
- `TArray`, `TMap` and `TSet` of those (see [Collections](collections.md)).
- Your own `USTRUCT()`s, kept as values, with their functions (see [Logic that several scripts share](modules.md)).
- `FMatchTask`, a method that waits, to stop it or wait for it (see [Coroutines](coroutines.md)).

Numbers are C++'s: `0.1` is a `double` and `0.1f` a `float`, and an `int32` goes round to the other end past 2147483647.
These differ:

| You write | C++ | The match |
|---|---|---|
| `V.X`, `V.Size()` and a sum of an `FVector`'s | a `double` | a `float`: about 7 digits. For more, keep the parts in `double` fields |
| `FMath::FInterpTo`, `SmoothStep`, `GridSnap`, `Wrap` and the `Interp` functions of a `double` | work in 64 bits | work in 32 bits. `Max`, `Min`, `Clamp`, `Lerp`, `Abs`, `Sqrt`, `Pow`, `Fmod`, the rounding and the angle functions keep a `double` |
| `5u`, `0xFF000000` | a `uint32`, with no sign | a mask, or a number to store: `Color & 0xFF000000`. Other sums of one are refused (`PUE0004`): write an `int64`, as `5LL` |

**A `const T&`** is another name of what it's made of, as in C++. Where the match would have to copy it (an argument, an item
of an array handed to a `T&`) and your code could tell, it is refused (`PUE0005`):

```cpp unreal fragment
void AHero::Heal(const int32& Amount) { Hp += Amount; Shield += Amount; }
Heal(Hp);                                     // PUE0005: Hp changes while Heal reads it as Amount
void AHero::Heal(int32 Amount) { ... }        // Take it by value
```

Two items of one array are taken for two: `Trade(Slots[A], Slots[B])` with `A` and `B` the same hands the method two copies of
that item, and the last one is kept.

**An `#if`** in simulated code takes one side on every machine, so it can ask only what all of them agree on: numbers, your
file's own `#define`s, `WITH_EDITOR` (0: the match has no editor) and `ENGINE_MAJOR_VERSION`. `PLATFORM_WINDOWS`,
`UE_BUILD_SHIPPING`, `DO_CHECK` and a macro of a header are refused (`PUE0002`): players' machines would play two matches. Use a
`UPROPERTY`, or write it in `Tick`.
:::

Math is the match's own, bit for bit the same on every machine. Random numbers are the match's too: see
[Random numbers](random.md).

A simulated class can extend another (see [Inheritance](inheritance.md)), and the match's code can wait, in the
match's time, which stops while the match is paused (see [Coroutines](coroutines.md)).

:::godot
- **Moving and turning**: `translate`, `rotate_y`, `look_at` and the others work as in Godot, with `Quaternion` math.
- **Waiting**: `await get_tree().create_timer(0.4).timeout`, `await get_tree().physics_frame`, or a function of yours
  that waits.
:::

## Code over many objects

:::unity godot godot-csharp web
A static {{tick-method}} that takes several simulated classes runs once for each object that has them all. Use it in
place of looking up another script of the same object.
:::

:::unreal
What several kinds of Actors share is a `USimulatedComponent` with its own fields and its own simulated methods, which run
once for each Actor that has it. The Actor's methods read and change it as their own, and it reaches its Actor by
`GetOwner()`.
:::

:::godot
Here a `SimulatedComponent` child (`Stunnable`) adds data to the node above it, and a `SimulatedSystem`, which holds no
state of its own, runs over every node that has the parts its function asks for.
:::

```csharp unity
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

```csharp unity support file=Stunnable.cs
public class Stunnable : SimulatedIdentity
{
    public float secondsLeft;
}
```

```gdscript godot file=stun_system.gd
class_name StunSystem
extends SimulatedSystem


#@simulate @before(Stages.PHYSICS)
static func recover(guard: Guard, stunnable: Stunnable, delta: float) -> void:   # each node with both
	stunnable.seconds_left = maxf(0.0, stunnable.seconds_left - delta)
```

```gdscript godot support file=guard.gd
class_name Guard
extends SimulatedIdentity

var speed := 3.0
```

```gdscript godot support file=stunnable.gd
class_name Stunnable
extends SimulatedComponent

var seconds_left := 0.0
```

```csharp godot-csharp file=Guard.cs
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

```csharp godot-csharp support file=Stunnable.cs
public partial class Stunnable : SimulatedComponent
{
    public float SecondsLeft;
}
```

```ts web file=guard.ts
import { before, defineEntity, Match, simulate, Simulated, Stages } from "@purrnet/cheetah";

export class Stunnable extends Simulated {
    secondsLeft = 0;
}

export class Guard extends Simulated {
    speed = 3;

    @simulate @before(Stages.Physics)
    static recover(guard: Guard, stunnable: Stunnable) {     // each entity with both
        stunnable.secondsLeft = Math.max(0, stunnable.secondsLeft - Match.deltaTime);
    }
}

export const StunnedGuard = defineEntity({ guard: Guard, stunnable: Stunnable });
```

```ts web support file=spawn-examples.ts
import { Events, on, Simulated } from "@purrnet/cheetah";
import { Enemy } from "./enemy.js";
import { Wolf } from "./wolf.js";
import { StunnedGuard } from "./guard.js";

export class SpawnExamples extends Simulated {
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        Enemy.spawn({ owner: e.player });
        Wolf.spawn();
        StunnedGuard.spawn();
    }
}
```

```cpp unreal
UCLASS()
class UStunnable : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() float SecondsLeft = 0;
};

UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Speed = 300;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStunnable> Stun;

	AGuard() { Stun = CreateDefaultSubobject<UStunnable>(TEXT("Stun")); }

	SIMULATE(Before = Stages::Physics) void Recover()   // each guard, with its own part
	{
		Stun->SecondsLeft = FMath::Max(0.f, Stun->SecondsLeft - Match::DeltaTime());
	}
};
```

:::web
`defineEntity` makes an entity of several classes: `StunnedGuard.spawn()` makes one with a `Guard` and a `Stunnable`.
:::

## Data with no object

:::unity godot-csharp
An entity needs no object. A struct of fields, a component, made with `Match.Spawn` has no {{scene-object}}: a game of
thousands of bullets pays for none. Static tick methods run over the entities that have the components they take, and
plain code reads them each frame to draw them its own way.

```csharp unity project=bullets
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

```csharp godot-csharp project=bullets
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
:::

### Reading a batch in a view

One view can draw every bullet. Ask for the component each frame to get the same blended values a view would
see. Copy a field into your own buffer for an instanced mesh, or read the batch once to build your own instance
data. Rows can move when entities spawn or disappear. Use the returned count for this frame.

:::unity
For a position buffer, use `bullets.CopyTo(positions, b => b.position)`. For whole components use
`bullets.CopyTo(buffer)`. Both accept arrays and spans, including `nativeArray.AsSpan()`. Give the destination
room for `bullets.Count` elements. The following view converts each row directly into a matrix, then draws
in groups small enough for Unity's default instancing settings.

```csharp unity project=bullets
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

```csharp unity fragment
bullets.Read(rows =>
{
    int i = 0;
    foreach (ref readonly var b in rows)
        at[i++] = Matrix4x4.Translate(b.position);
});
```
:::

:::web
Use the component exported by your game. A three-component position needs three consecutive numbers per bullet.
`copyTo` returns the number of bullets. For custom packing, resolve fields once inside `read` and use them before
the callback returns. No model or JavaScript object is created for each bullet.

```ts web project=bullet-view
import type { Component, Simulation, Vector3 } from "@purrnet/cheetah";

let positions = new Float32Array(0);
export function update(sim: Simulation, Bullet: Component<{ position: Vector3 }>) {
    const bullets = sim.findAll(Bullet);
    if (positions.length < bullets.count * 3) positions = new Float32Array(bullets.count * 6);
    return bullets.copyTo(positions, "position");
}
```

For example, the second axis of each position gives you the heights.

```ts web fragment
bullets.read(rows => {
    const position = rows.field("position");
    for (let i = 0; i < rows.count; i++) heights[i] = position(i, 1);
});
```
:::

:::godot
Use the component and field names from the game. The extension packs the field in native code and replaces the
contents of your packed array. For custom packing, `read` hands the callback a packed byte copy of the rows and
the distance in bytes between them. `Simulated.find_all(Enemy)` still finds nodes.

```gdscript godot fragment
var positions := PackedVector3Array()

func _process(_delta: float) -> void:
    var bullets := Purr.find_all("Bullet")
    var count := bullets.copy_to(positions, "position")
    # Upload positions for count instances.
    bullets.read(func(bytes: PackedByteArray, stride: int) -> void:
        # A Vector3 at offset 0, for a Bullet whose first field is position.
        for i in count:
            var x := bytes.decode_float(i * stride)
            # Use x in your own layout.
    )
```
:::

:::unreal
Use the component and field names of the match: a class by its C++ name, a field by its own. This needs no Actor for each
one, so a component drawn by an Instanced Static Mesh can hide its Actors.

```cpp unreal fragment
// A plain Actor's: TArray<FVector3f> Positions, kept from frame to frame
UPurrMatch* Match = GetGameInstance()->GetSubsystem<UPurrMatch>();
const int32 Count = Match->CopyTo("AShip", "Heading", Positions);
Match->Read<FVector3f>("AShip", "Heading", [&](const auto& Rows)
{
	for (int32 I = 0; I < Rows.Num(); ++I) WriteInstance(I, Rows[I]);
});
```

In a Blueprint, **Copy Match Field** does it: choose the Class and the Field in its Details, a variable of the class (or of
a Component it has) or its Actor Location, Rotation or Transform. Values is an array for a Niagara system or an instanced
mesh, and two nodes of one class give their values in the same order.
:::

:::godot-csharp
For a sequential component with numeric or vector fields, `Match.FindAll<Bullet>()` copies just its rows
across the Godot boundary. Reuse that result within the frame. `Read` sees the same snapshot as `CopyTo`.
Keep enough space for `Count` elements in your destination.

```csharp godot-csharp project=bullets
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

```csharp godot-csharp project=arena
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

```csharp godot-csharp fragment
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
:::

:::unity
## What a simulated script can't be

Each is refused at its line, with what to write instead:

- **A constructor** (PCS0503): set starting values on the fields, or in `[On<Events.EarlySpawned>]`.
- **A generic class** (PCS0500): write a class for each type, and put what they share in a base class (see
  [Inheritance](inheritance.md)).
- **Two script classes in one file** (PCS0526): Unity saves one script class a file, so move each to its own file,
  named after it.
:::

A line the match can't run is refused before Play, at its line, with what to write instead.
