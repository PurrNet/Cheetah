---
title: Physics
features: [physics-3d, character-controller]
---

The match has a 3D physics of its own (the Box3D package): bodies that fall, collide, slide and are held by joints,
the same on every machine, rolled back and replayed with the match, and checked every tick. You make its bodies and
colliders with your engine's own tools, and your simulated code pushes them, asks the world what is where, and hears
what touched what. 2D games have [2D physics](physics2d.md).

:::unity
Your scenes keep their `BoxCollider`, `SphereCollider`, `CapsuleCollider`, `MeshCollider`, `TerrainCollider` and
`CharacterController` as you made them, and what the match moves has the package's body beside them: a
`PurrRigidbody`, with the fields and members of Unity's `Rigidbody`, held by the package's joints (`PurrHingeJoint`
and the others, each with the fields and members of Unity's). When purr builds the game it bakes them into the
simulation's own physics. Your simulated code reaches its `PurrRigidbody`, asks `Physics.Raycast` and hears
`OnCollisionEnter` and `OnTriggerEnter` as a Unity script does. Unity's own physics is left as your project has it: a
`Rigidbody` of Unity's own is Unity's, and the match has nothing of its object.

This page says what is taken, what is refused and what to write instead, and where the simulation behaves differently
from Unity's PhysX.
:::

:::godot godot-csharp
You make the bodies with Godot's nodes: extend a simulated body ([which one](scripts.md)), add `CollisionShape3D`
children, and set the Inspector as usual. Plain `StaticBody3D` nodes of your main scene are in the match by
themselves, and so are `RigidBody3D`, `AnimatableBody3D` and `CharacterBody3D` nodes with no script. One with a plain
script is too, and that script can't move it, which the build warns of. A wall, a platform or an area goes
where [the node it's under](#a-body-under-a-node-that-moves) goes. Godot's own physics never moves a
simulated body. The runner freezes rigid bodies and updates the nodes' transforms from the match.

**Reading physics from a HUD.** In plain code, including a view, the node's floor query and rigid body velocity
belong to Godot. A character can report false while standing on a platform and a moving ball can report zero speed.
Save the value in a simulated field and read that field from the HUD once the frame is shown.
In both 2D and 3D, the build flags plain reads of character contacts, character velocity and rigid body velocities
when it can identify the simulated body (PGD0115 in GDScript, PGC0010 in C#). Give HUD parameters the simulated
script's type. A dynamic lookup such as `get_node("Player").is_on_floor()` can still return Godot's local result
without a diagnostic.

- On a character, declare `var grounded := false` and set `grounded = is_on_floor()` immediately after
  `move_and_slide()` in the simulated tick. In C# use `public bool Grounded;` and `Grounded = IsOnFloor();`
  after `MoveAndSlide();`. The HUD reads `player.grounded` or `player.Grounded`.
- On a rigid body, declare `var shot_speed := 0.0` and set `shot_speed = linear_velocity.length()` in the
  simulated tick. In C# use `public float ShotSpeed;` and `ShotSpeed = LinearVelocity.Length();`. The HUD reads
  `ball.shot_speed` or `ball.ShotSpeed`. This samples speed at that line. A later impulse or collision can change it.
:::

:::web
You put a body and its colliders on an entity with `defineEntity`, beside the entity's state (a {{simulated-class}}),
and spawn it from simulated code. `@purrnet/three` moves the entity's model from its body every frame.
:::

:::unreal
You make the bodies with Unreal's own components: a simulated Actor's Box, Sphere and Capsule Collision and the simple
collision of its Static Meshes are its shapes, and a **Purr Body** component (Add > Purr Body) lets the physics move it.
What the level has beside its simulated Actors (meshes, Blocking Volumes, Landscapes) is the scenery they meet.

Unreal's Chaos isn't the same on two machines, so the match doesn't use it: it steps Box3D over the same collision, and
the runner puts each Actor where its body is. Leave **Simulate Physics** off on the components of a simulated Actor. A
simulated line calls the Purr Body, never the component.
:::

## Bodies and colliders

A body is **dynamic** (gravity and pushes move it), **kinematic** (only your code moves it, and it can push
dynamic bodies) or **static** (scenery: never moves). Its colliders (boxes, spheres, capsules, convex hulls, and for scenery
triangle meshes and height maps) give it its shape and, from their volume, how it turns. A collider can be a
**trigger**: bodies pass through it and it hears what comes in and goes out. Simulated code pushes a body by an
impulse, a force or a torque, or sets its speed.

```csharp unity
public class Crate : SimulatedIdentity
{
    public bool wantsToJump;

    [Simulate]
    void Jump()
    {
        var rb = GetComponent<PurrRigidbody>();
        if (wantsToJump)
            rb.AddForce(Vector3.up * 5, ForceMode.Impulse);
    }
}
```

```gdscript godot file=crate.gd
class_name Crate
extends SimulatedRigidBody3D

var wants_to_jump := false


#@simulate
func _jump(_delta: float) -> void:
	if wants_to_jump:
		apply_central_impulse(Vector3.UP * 5.0)
```

```csharp godot-csharp file=Crate.cs
public partial class Crate : SimulatedRigidBody3D
{
    public bool WantsToJump;

    [Simulate]
    void Jump()
    {
        if (WantsToJump)
            ApplyCentralImpulse(Vector3.Up * 5f);
    }
}
```

```ts web
import { defineEntity, Events, on, Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    wantsToJump = false;

    @simulate jump(body: Physics3D.Body) {
        if (this.wantsToJump) body.impulse = new Vec3(0, 5, 0);
    }
}

export const Floor = defineEntity({
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(40, 1, 40) }),
});

export const Crate = defineEntity({
    crate: CrateState,
    body: new Physics3D.Body({ type: "dynamic" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1), friction: 0.6, bounce: 0.2 }),
    top: new Physics3D.BoxCollider({ size: new Vec3(0.6, 0.6, 0.6), offset: new Vec3(0, 1.2, 0) }),
});

export class Level extends Simulated {
    @on(Events.Started) static build() {
        Floor.spawn({ position: new Vec3(0, -0.5, 0) });
        Crate.spawn({ position: new Vec3(0, 4, 0), crate: { wantsToJump: true } });
    }
}
```

```cpp unreal
UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() bool bWantsToJump = false;

	ACrate()
	{
		UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));   // #include "Components/BoxComponent.h"
		Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		RootComponent = Box;
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));   // #include "PurrBody.h"
	}

	SIMULATE() void Jump()
	{
		if (bWantsToJump)
			Body->AddImpulse(FVector(0, 0, 500), true);   // true: a change of its speed, whatever it weighs
	}
};
```

A body's speed and place are the match's like any field: a snapshot, a rollback and a player who joins later have them.
Move a body by its own members (its place, its speed, a push), not by the object's transform, which the physics writes
from the body after each step.

:::unity
### The match's body: `PurrRigidbody`

Add Component > PurrNet Cheetah > Purr Rigidbody, beside Unity's colliders. It has the fields of Unity's
`Rigidbody` in the Inspector (Mass, Linear and Angular Damping, Automatic Center Of Mass, Use Gravity, Is Kinematic,
Collision Detection, Constraints) and its members in code. The object has no body in Unity's own physics: nothing of
Unity's moves it, and the simulation's physics does, as on this whole page. A `transform.position` or
`transform.rotation` written in simulated code puts the body there at the next step, its speed kept, as Unity's does; in
a tick that also sets `rb.position` or `rb.rotation`, those win. To move a kinematic body so that it pushes and carries
what it meets, send it with `rb.MovePosition(...)`. What it takes and refuses in code is under
[Your object's `PurrRigidbody` in simulated code](#your-objects-purrrigidbody-in-simulated-code), below.

**Objects made with Unity's own** are made the package's by a right-click:

- **On the object in the Hierarchy, PurrNet Cheetah > Make Bodies Simulated** (Unity's GameObject menu has it
  too): the objects selected and everything under them.
- **On the `Rigidbody`, `WheelCollider` or joint itself in the Inspector, Make Simulated (PurrRigidbody)**: that object
  alone.

Each `Rigidbody`, `WheelCollider` and joint of Unity's becomes the package's of its name (`PurrRigidbody`,
`PurrWheelCollider`, `PurrHingeJoint`...) with its values, and so does what a joint holds them to and the rest of a
car's wheels, so a rig is made whole; Undo brings them back. From an editor
script, `PurrBodies.MakeSimulated(gameObject)`. What it leaves, each said in the Console with what to do: an object
`UnityOnlyPhysics` keeps, and a `Rigidbody` another component on the object requires (Unity's `ConstantForce`, a
script with `[RequireComponent(typeof(Rigidbody))]`), which stays beside the `PurrRigidbody` until that component is
gone or names the `PurrRigidbody`. It follows no field of a script: a `public Rigidbody target;` that named a body it
replaced is left empty, and is written `public PurrRigidbody target;`.

**For a prefab**, open it first, or convert it from an editor script. Its variants, the prefabs that contain it and the
ones placed in your scenes keep the values they changed: a `Truck` you gave a mass of 2 in one level still has 2. This
happens as the prefab is saved, in closed scenes too, and the Console lists the files it changed. A scene that is open
only needs a save. A joint or a wheel that a variant or a scene added itself stays Unity's, and the Console says where:
open it and use Make Bodies Simulated there too.

**A `Rigidbody` of Unity's own is Unity's physics'.** Its object and everything under it stay Unity's: the match has
no body for it and none of those colliders, and Unity's physics moves it as in any Unity project. Use it for what
only this machine shows (debris, a ragdoll after death, an effect's pieces): it lands on the level's colliders with
nothing set up ([What Unity sees of the simulation's objects](#what-unity-sees-of-the-simulations-objects), below).
Unity's own joints hold Unity's own bodies and aren't read. The build says nothing of one, but where it surely isn't
meant:

| You have | The build says |
|---|---|
| A `Rigidbody` and a `PurrRigidbody` on one object | A warning: Unity's physics moves the `Rigidbody`, so the object's physics stays Unity's own and the `PurrRigidbody` is left out of the simulation. Remove the `Rigidbody` for the match to have the body, or the `PurrRigidbody` to keep it Unity's |
| A `Rigidbody` that isn't **Is Kinematic** on an object the match places (one with a `PurrEntity` or a simulated class) | A warning: Unity's physics and the match both move it. Make it a `PurrRigidbody` (the right-click above), or to keep the `Rigidbody` for what only shows, make it Is Kinematic |
| A simulated class whose code reaches its body, on an object whose body, or one above it, is Unity's own | An error, naming the object and the right-click above |

`UnityOnlyPhysics` (Add Component > PurrNet Cheetah > Unity Only Physics) keeps an object's colliders, and those
under it, Unity's own where it has no such body: a collider that only Unity should have (a plane a mouse's ray
clicks).

### What purr bakes

| In Unity | In the simulation |
|---|---|
| An object with a `PurrRigidbody` | An entity with a body: dynamic, or kinematic with **Is Kinematic** |
| A `Rigidbody` of Unity's own, its colliders and everything under it | Nothing: Unity's physics has them (above) |
| **Use Gravity** off | The body falls by no gravity |
| **Linear Damping** and **Angular Damping** | The same damping |
| **Collision Detection** Continuous Dynamic | A bullet: swept against every body, other Continuous Dynamic ones included. Turn it on for whichever body is fast: a stick that swings at a ball needs it on the stick. Every fast body is swept against what doesn't move, as Continuous asks. Continuous Speculative is the same as Continuous |
| **Constraints** | The same axes locked, in the world's axes |
| **Mass** | The body's mass, whatever its colliders' sizes. Its colliders spread it through their volume and turn it by the inertia that gives, as Unity's **Automatic Tensor** does |
| **Automatic Center Of Mass** off, and its **Center Of Mass** | The same center, in the body's own axes |
| `BoxCollider`, `SphereCollider`, `CapsuleCollider` (along X, Y or Z) | A box, a sphere, a capsule, with its **Center**, sized by the object's scale as Unity sizes it: a box by each axis, a sphere by the largest axis, a capsule's length by its own axis and its width by the larger of the other two. A capsule no longer than it's wide is a sphere, as in Unity |
| `MeshCollider`, not **Convex**, with no `PurrRigidbody` on its object or above it | Scenery: a static body with the mesh's triangles, scaled, turned and placed as Unity has it. The editor exports the mesh for the simulation as it builds the game, a model's or one kept in the scene or prefab itself (ProBuilder's) alike, and builds once more by itself when a mesh is new. One with no Mesh, a trigger, or one on a `PurrRigidbody` is left out and said: tick **Convex** for a `PurrRigidbody`'s |
| `MeshCollider` with **Convex** | A hull of the mesh's points, on any body, as a box is: a `PurrRigidbody`'s, or scenery's. The simulation's hull keeps at most 128 corners, 128 faces and 128 edges, the furthest out, where Unity's keeps 255 faces: a mesh whose hull has more is said, and one with no inside (flat) is left out |
| A Terrain's `TerrainCollider`, with no `PurrRigidbody` on its object or above it | Scenery: the terrain's heights and holes, where Unity has the terrain, neither turned nor scaled, as Unity's never is. The editor exports the terrain as it does a mesh. Up to 2049 by 2049 heights (a **Heightmap Resolution** of 2049); a larger one, one turned, a trigger, or one on a `PurrRigidbody` is left out and said. Its trees aren't carried: a terrain whose trees have colliders says so |
| Several colliders of one kind on an object (an L of two boxes) | Each one: the first in the Inspector is the object's, and each after it one more part of the body |
| **Material** (a Physics Material) | Its **Dynamic Friction** and **Bounciness**, and its **Friction Combine** and **Bounce Combine**: how it mixes with the other collider's, as in Unity. A collider with none has the project's **Default Material** (Project Settings > Physics), or else Unity's own: a friction of 0.6 and no bounce, both averaged with the other's |
| **Is Trigger** | A sensor: bodies pass through it, queries meet it, and it sends `OnTriggerEnter` and `OnTriggerExit` (below) |
| A collider on a child of a `PurrRigidbody`'s object, at any depth | A part of that body, placed and turned as the child and the objects between put it, and where simulated code moves or turns one of those (`stick.transform.localPosition = reach`, a door turned on its hinge), the part goes with it from the next step, as in Unity. The child needs no `PurrRigidbody` of its own: one that has one is a body by itself (below) |
| `PurrWheelCollider` on a `PurrRigidbody`'s object or a child of it | A wheel of that body ([Cars and wheels](cars.md)) |
| A collider with no `PurrRigidbody` on or above it | Scenery: a static body, the match's and Unity's both. Where your code moves or turns its object or one above it (`transform.position += ...`, a door's hinge object turned), the body goes where the Transform is at each step, turned as it is, as Unity moves the collider. That is so of another object's script too (`wall.position = open`, a wall with nothing but its collider) |
| **Fixed Timestep** (Project Settings > Time) | Nothing: it is only for Unity's own physics. The match steps at [its tick rate](settings.md#the-tick-rate) |
| **Gravity** and **Bounce Threshold** (Project Settings > Physics) | The same, set as the match starts |
| **Default Max Angular Speed** (Project Settings > Physics) | How fast a dynamic body may spin, as in Unity, up to a quarter of a turn a tick ([below](#where-it-behaves-differently-from-unity)) |
| **Sleep Threshold** (Project Settings > Physics), where you changed it | The speed a body falls asleep below, as in Unity, but at least 5 centimeters a second where you raised it. At 0 no body sleeps |
| The object's **Layer**, and the **Layer Collision Matrix** (Project Settings > Physics) | Each of its colliders on that layer, meeting the layers its row of the matrix meets, as in Unity |

The build warns of any other setting you changed that does nothing in the match, such as a collider's **Exclude Layers** or the
project's **Default Solver Iterations**.

An inactive object or a disabled collider is left out. An object with `UnityOnlyPhysics` or a `Rigidbody` of Unity's
own, and everything under it, stays Unity's own.

**An `Animator` or `Animation` of Unity's moves no collider in the match.** A lift whose clip takes it up and down does
so on the screen alone, and its collider stays where the scene has it. The build warns of one whose clips move, turn or
size a collider. Move the lift in a `[Simulate]` method with `MovePosition` on a kinematic `PurrRigidbody` instead, or
where only its looks should move, animate a child that has no collider. One with an Avatar can be a
[`PurrAnimator`](animator.md), which the match plays. What else a clip of Unity's does stays on the screen too: a collider
or an object it turns on and off, an attack's hitbox say, is in the match as it was saved (turn it on and off in a
`[Simulate]` method), and so is a collider's own size. The build says nothing of those, nor of clips inside a model's
file (`.fbx`) or an `.asset`, of the Animator a model brings with it, of a Timeline's clips, of clips your code starts,
or of an object whose own class turns its collider on and off.

Colliders are as large as their objects are, as Unity's: `transform.localScale = ...` in simulated code, on an object
or one above it, sizes them from the next step, as the match goes or on the lines right after an `Instantiate`. That goes
for scenery, a `PurrCharacterController`, whose `height`, `radius` and `center` still read as the Inspector has them,
and a `PurrWheelCollider`. A scale of -1 on an axis mirrors them; at 0 they're too small to meet anything, and are back
once it's larger. A `PurrRigidbody` keeps its mass and its speed, and turns as its new size makes it. One that
rests wakes, and one that grows into the floor is pushed out of it, where Unity leaves a sleeping one sunk in. A
collider on an animated bone goes with its animation and with the animator's object both. Two things to know:

- A `MeshCollider` turned under an object whose scale isn't the same on every axis is built again at each new scale:
  size one now and then, not every tick. The others are cheap to size.
- A `PurrWheelCollider` stays where it was built on its car, whatever moves its object.

**A `PurrRigidbody` under another object goes along where code moves that object**, as in Unity, kinematic or not. After
`ragdoll.transform.position = start` the bodies under it are at the start too from the next step, each at the speed it had.
A turn or a scale of the object takes them along as well, and so do `SetParent(hand, false)` and a `CharacterController`'s
`Move`.

Where physics moves the object (a speed, a force, `MovePosition`), the bodies under it stay behind. Hold them to it with a
joint, or give the child colliders and no `PurrRigidbody`. In Unity, a kinematic one goes along there too.

**Not carried yet, and said as a warning of the object when the game is built** (the rest of the game still builds and
plays): a `MeshCollider` that isn't **Convex** on or under a `PurrRigidbody`, a terrain's trees,
`ArticulationBody`, `Cloth`, `ConstantForce`, and a `BoxCollider` turned under an object scaled unevenly (a parent
scaled (2, 1, 1) with a child turned 45 degrees), which shears it out of being a box: scale the parent the same on
every axis, or don't turn the child. A dynamic `PurrRigidbody` with no collider is said too: it falls and is pushed
by its mass, but nothing turns it and nothing bumps into it. A `PurrRigidbody` has no **Inertia Tensor** of its own:
the body turns as its colliders make it, as Unity's **Automatic Tensor** does, and the right-click says so of a
`Rigidbody` that had one.
:::

:::godot
In simulated code, `position` and `global_position` of a physics body are both its place in the world, and so are those of a
`TileMapLayer` whose tiles collide. For a body at x = 2 under a parent that is moved by 10 along x, both are 12. Write
`global_position` to make that explicit. On a node without a body, `position` is its place on its parent. In `_process` and
other code of Godot's own, a body's `position` is that too.
:::

:::godot-csharp
In simulated C# code, `Position` and `GlobalPosition` on a physics body, and on a `TileMapLayer` whose tiles collide, both
read and write world coordinates.
For a child body at local X = 2 under a parent translated by 10 along X, both read 12. Use `GlobalPosition`
to make that explicit. On a node without a body, `Position` is parent-relative. Ordinary Godot view code
also uses parent-relative `Position` on a body.

To move a scriptless platform, assign the deck itself to `[Export] public AnimatableBody3D Deck;`
in the Inspector. In a simulated method, read `var p = Deck.GlobalPosition;` and write
`Deck.GlobalPosition = new Vector3(p.X + 2f * Match.DeltaTime, p.Y, p.Z);` to move it at 2 metres per second.
Or move a simulated node the deck is under, and [the deck goes with it](#a-body-under-a-node-that-moves).
:::

:::godot godot-csharp
### What the match takes of Godot's nodes

| In Godot | In the match |
|---|---|
| `RigidBody3D`, `AnimatableBody3D`, `StaticBody3D` (a simulated script or none) | A dynamic, kinematic or static body. One that moves is shown by its node |
| A `CharacterBody3D` that extends `SimulatedCharacterBody3D` | A character, moved by its own code (A character, below) |
| The body's **Mass**, **Center of Mass** (Custom), **Linear** and **Angular Velocity**, **Gravity Scale**, locked axes | The same |
| **Linear** and **Angular Damp**, Combine or Replace | The project's default (0.1) plus the body's, or the body's |
| **Continuous CD**, **Can Sleep** off, **Sleeping** | Swept against every body, never sleeps, starts asleep |
| A `StaticBody3D`'s or `AnimatableBody3D`'s **Constant Linear** and **Constant Angular Velocity** | The same: a conveyor belt or a turntable, which stays where it is and carries bodies and characters ([Conveyor belts](#conveyor-belts)) |
| A frozen `RigidBody3D` | A static or kinematic body by its **Freeze Mode** |
| The project's **Default Gravity** and **Default Gravity Vector** | The match's gravity |
| With Jolt Physics, the project's **Max Angular Velocity** (**Jolt Physics 3D > Limits**) | How fast a body spins, up to a quarter of a turn a tick |
| The project's **Sleep Threshold Linear**, or with Jolt Physics its **Allow Sleep**, **Sleep Velocity Threshold**, **Bounce Velocity Threshold** and **World Node** | The same |
| `CollisionShape3D` children: `BoxShape3D`, `SphereShape3D`, `CapsuleShape3D` | A box, a sphere, a capsule |
| `ConvexPolygonShape3D`; `CylinderShape3D` | A convex hull; a cylinder as a hull of its two rims, 16 points each |
| `ConcavePolygonShape3D`, `HeightMapShape3D` on a `StaticBody3D` | A triangle mesh; a height field. Solid from the front only: what comes from behind goes through |
| `CollisionPolygon3D` | A convex hull for each convex piece of it |
| A CSG shape with **Use Collision** on, a `GridMap` | A static body: the shape's triangles; the shapes of the grid's tiles, boxes side by side joined into one |
| A second shape of a kind | One more part of the body |
| The node's scale and the shape's | In the shape: a box's size by each axis, a sphere's radius by the largest, a capsule's radius by x and z and its height by y |
| Collision Layer and Collision Mask | The same, met by Godot's rule: a body meets what its own mask has (Layers, below) |
| Bodies and joints under the root of a scene your code instantiates | The same, placed where the code puts the root |

Use a rigid body for an object that responds to impulses, such as a ball. Move an animatable body
such as a gate by setting its position and orientation each tick. It can push the ball, but it has
no rigid body velocity or impulse members. For a character, set its velocity and call
`move_and_slide()` (`MoveAndSlide()` in C#).

**Refused, each with what to do:** a shape of another class, `WorldBoundaryShape3D` or `SeparationRayShape3D`
(PGD0087: a wide flat box does a floor's work); a `ConcavePolygonShape3D` or `HeightMapShape3D` on a body that moves,
or a height map in a scene code instantiates (PGD0088: use a convex shape on what moves); a rigid body's own **Inertia**,
**Constant Force** or **Constant Torque** (PGD0092: push it from its script's tick); a physics body's own `scale` set by
code (PGD0015; PGC0003 in C#: scale a node it's under). A game has 2D physics or 3D, not both (PGD0091 in GDScript,
PGC0002 in C#).

**Left out, each with a warning** (PGD0092): an `Area3D`'s **Gravity** or **Damp Space Override**: keep what enters and leaves
a `SimulatedArea3D` in a list, and push each from its tick. A rigid body's **Custom Integrator**: gravity and damping still move it, so where its script does
those, set its Gravity Scale to 0 and both its Damp Modes to Replace. Any other setting you changed that does nothing in the match,
such as **Collision Priority**, or a mesh's **Backface Collision** (make a thin wall a box). A body an `AnimationPlayer` moves stays where the scene
has it: move it from its own script's tick. A plain script, its own or that of a node it's under, doesn't move it either:
make that script simulated.

### A body under a node that moves

As in Godot, a `StaticBody3D`, an `AnimatableBody3D` and an `Area3D` go with the node they're under, at any depth: a wall
under a pivot that turns, a deck under a cart, a reach under a character. That node is a simulated one or a physics
body, in a scene of yours or one your code instantiates. Where it goes, they go at the next physics step, their shapes
as large as its scale makes them, and they're freed with it. What stood on a wall that went falls, and what a wall comes
against is pushed.

These stay out of it:

- **A `RigidBody3D` or a `CharacterBody3D` goes its own way**, wherever it is in the scene.
- **Top Level** on the body, or a plain `Node` between the two, keeps it where the scene has it, as in Godot.

That's for the main scene's and a level's bodies. A simulated node that isn't a body still goes along with the simulated one
above it, and in a scene your code makes a body with Top Level on starts from where that scene's root is put. The build
warns of both (PGD0092), and says what to do instead.

A platform's own script moves it as what it's under takes it along. It moves it in the world: `position` of a physics
body is its `global_position`.
:::

:::godot-csharp
A body's place is its body's: `Reparent` or `AddChild` that moves a physics body node, or puts a node under one, is
refused (PGC0007).
:::

:::web
### Bodies and colliders on an entity

`defineEntity({ ... })` names each part of the entity: at most one `Physics3D.Body` (PTS0008), its colliders
(`BoxCollider`, `SphereCollider`, `CapsuleCollider`, `HullCollider`, and for a static body `MeshCollider`), and the
state classes that hear and move it. A second collider is one more part of the body, at its `offset`. `spawn` takes
the entity's place and any field to override (`crate: { hp: 50 }`, `body: { velocity: ... }`). `new` and `spawn` of its class
make the same entity ([A class with a body](spawning.md#a-class-with-a-body)). Call `defineEntity`
once, as a top-level `const` (PTS0002), and spawn in simulated code. A car's wheels are parts too:
[Cars and wheels](cars.md).

| On the body | Meaning |
|---|---|
| `type` | `"dynamic"` (the default), `"kinematic"` or `"static"` |
| `position`, `rotation`, `velocity`, `angularVelocity` | Where it is and how it moves: read and set in simulated code |
| `impulse`, `angularImpulse`, `force`, `torque` | A push given in this tick's step |
| `mass`, `gravityScale`, `linearDamping`, `angularDamping` | How it falls and slows; a `mass` of 0 is what its colliders weigh by their `density` |
| `maxAngularVelocity` | How fast it may spin, in radians a second ([below](#how-fast-bodies-spin)) |
| `lockPositionX` ... `lockRotationZ` | Axes it doesn't move or turn along |
| `bullet` | Swept against every body, other bullets included, so it can't pass through a thin one. Set it on whichever body is fast |
| `layer`, `mask`, `group` | What it meets (Layers, below) |
| `asleep`, `sleeping`, `sleepSpeed`, `enabled` | Starts asleep; may sleep at all; below what speed; in the physics at all |

A collider has its `size` (whole width, height and depth, not half), `radius` or `height`, `offset`, `rotation`,
`density`, `friction`, `bounce` and `trigger`. `Physics3D.gravity`, `substeps`, `hitSpeed`, `bounceSpeed`,
`sleeping` and `maxAngularVelocity` set the world, read and written in simulated code. A game has `Physics3D` or
`Physics2D`, not both (PTS0004).

A state class's method takes the entity's other parts as parameters (`jump(body: Physics3D.Body)`), and a `static`
method with parts as parameters runs for every entity that has them all. A second collider of a kind is asked for by the
name `defineEntity` gives it (`open(lid: Physics3D.BoxCollider)`):

```ts web
import { after, Physics3D, simulate, Simulated, Stages, type f32 } from "@purrnet/cheetah";

export class Lowest extends Simulated {
    static y: f32 = 100;

    @simulate @after(Stages.Physics) static track(body: Physics3D.Body) {
        if (body.position.y < Lowest.y) Lowest.y = body.position.y;
    }
}
```

#### How fast bodies spin

A body turns up to 45 degrees a tick unless you give it a limit, in radians a second. A body's own goes over the world's:

```ts web
import { defineEntity, Events, on, Physics3D, Simulated } from "@purrnet/cheetah";

export class Wheel extends Simulated {
    @on(Events.Started) static start() {
        Physics3D.maxAngularVelocity = 50; // every body with none of its own
        Top.spawn();
    }
}

export const Top = defineEntity({
    wheel: Wheel,
    body: new Physics3D.Body({ maxAngularVelocity: 7 }), // this one
    round: new Physics3D.SphereCollider({ radius: 0.5 }),
});
```

`-1`, the default of both, is no limit. With a higher limit than 45 degrees a tick, a body turns that far, up to 90. The
limit is put on a dynamic body as the tick's physics starts, so a hit can spin it faster until the next tick.
:::

:::unreal
### What the match takes of an Actor

| In the editor | In the match |
|---|---|
| A Purr Body, its **Type** Dynamic or Kinematic | the body, with its Mass (0: what its shapes weigh), Gravity Scale, damping, Max Angular Velocity, Start Awake, Use CCD and locks |
| **Max Angular Velocity** (Project Settings > Physics) | how fast a dynamic body may spin where it has no Max Angular Velocity of its own |
| A simulated Actor with collision and no Purr Body | a kinematic body, or a static one where its root is Static |
| Box, Sphere, Capsule and convex collision, at the component's scale | the same shapes, sized with the Actor: `SetActorScale3D` on it or on one it's attached to sizes them from the next step |
| Collision Presets: the Object Type and what it blocks | what meets what ([below](#layers)) |
| A component that blocks no kind of object | a trigger |
| A Physical Material's Friction, Restitution and Density | the shape's |
| A Physical Material's **Combine Modes** | how its friction and restitution mix with the other's, as in Unreal: averaged unless it says otherwise |
| A mesh set to **Use Complex Collision As Simple** | its triangles, on scenery and on a simulated Actor with no Purr Body |
| A Landscape | the ground its collision has, its holes too |
| **Kill Z** (World Settings), and **Enable World Bounds Checks** | what falls below it is [destroyed](spawning.md#removing-it-when-they-leave) |

The build says what would be fallen through: a mesh that blocks and has no simple collision (Static Mesh Editor >
Collision > Add Box Simplified Collision), and a Purr Body with no collision. It also warns of each setting you changed
that does nothing in the match, such as a component's **Inertia Tensor Scale** or a constraint's **Projection**.

Sub-stepping and the solver's options in Project Settings > Physics are for Unreal's own physics alone.

In simulated code the Purr Body has Unreal's names: `AddImpulse`, `AddAngularImpulseInRadians` (both with `bVelChange`),
`AddForce` and `AddTorqueInRadians` (for this tick: call them each tick they push; with `bAccelChange`, whatever it
weighs), `SetPhysicsLinearVelocity`, `GetPhysicsLinearVelocity`, `GetMass`, `SetMassOverrideInKg`, `SetEnableGravity`,
`SetLinearDamping`, `SetPhysicsMaxAngularVelocityInDegrees` (and `InRadians`), `SetUseCCD`, `SetSimulatePhysics`
(dynamic, or else kinematic, which stops it), `WakeAllRigidBodies` and the rest; [a blast](#a-blast) has those that push at a
point. In a Blueprint they're nodes of the Purr Body. Units are
Unreal's: centimeters, kilograms, Z up. `Tick` can't ask a body its speed: keep it in a `UPROPERTY` from simulated code.

`SetActorLocation` puts a dynamic body there. A kinematic one goes there over the physics step and pushes what is in its
way, so a lift is a kinematic body whose method calls `AddActorWorldOffset`. Let go with `SetSimulatePhysics(true)`, it
flies on at the speed it was moved at. `SetActorEnableCollision(false)` takes a body out of the match until it's true
again: nothing meets it and no trace finds it.
:::

:::unity
## Your object's `PurrRigidbody` in simulated code

In a `[Simulate]` method, `GetComponent<PurrRigidbody>()` is the object's own body (above). The method can take the
body as a parameter instead, which is the same thing:

```csharp unity
public class Hopper : SimulatedIdentity
{
    public bool wantsToJump;

    [Simulate]
    void Jump(PurrRigidbody rb)
    {
        if (wantsToJump)
            rb.AddForce(Vector3.up * 5, ForceMode.Impulse);
    }
}
```

A class whose code reaches its `PurrRigidbody` needs one on its object: the build stops with an error naming the
object where it has none, and adding the script in the Inspector adds a `PurrRigidbody` for you. A plain script (a
HUD, a camera) reads the match's body through the same component and can't change it ([What Unity sees of the
simulation's objects](#what-unity-sees-of-the-simulations-objects), below).

**Taken:** `linearVelocity` (and `velocity`), `angularVelocity`, `position`, `rotation`, `linearDamping` (`drag`),
`angularDamping` (`angularDrag`), `isKinematic`, `useGravity`, `collisionDetectionMode` (set), `AddForce`,
`AddTorque`, `AddRelativeForce` and `AddRelativeTorque` in every `ForceMode`, `Sleep`, `WakeUp`, `IsSleeping`,
`mass` (read and set; kept from 1e-7 to 1e9, as Unity keeps it, and a NaN leaves it as it was),
`maxAngularVelocity` (read and set, in radians a second; as in Unity, a copy that `Instantiate` makes has the project's again),
`automaticCenterOfMass`, `centerOfMass` (set: the body then turns about it; read: where the colliders center its
weight, or where you set it), `worldCenterOfMass` and `ResetCenterOfMass`; `MovePosition`, `MoveRotation` and `Move`
(A body sent to a place, below); `SweepTest` and `SweepTestAll`
([What a body would meet](#what-a-body-would-meet), below); `AddExplosionForce`, `AddForceAtPosition`,
`GetPointVelocity`, `GetRelativePointVelocity` and `ClosestPointOnBounds` (A blast, below); `constraints` and
`freezeRotation`, read and set, with `|=`, `&=` and `^=` too (`rb.constraints = RigidbodyConstraints.FreezePositionY |
RigidbodyConstraints.FreezeRotation;`: the body is held along those world axes from that tick's step).

**Refused, PCS0533, each with what to write:** the inertia (shape the colliders in the Inspector),
`interpolation` (the runner shows every object between ticks itself), `maxLinearVelocity`,
`maxDepenetrationVelocity` and the solver settings, and `new PurrRigidbody()` (give the object one in the Inspector).
A `ForceMode` must be said where the push is (`ForceMode.Impulse`), not kept in a variable.

**How fast bodies spin.** `Physics.defaultMaxAngularSpeed` is the project's limit. Set in simulated code, it's the limit of
the bodies made from then on, and those there are keep theirs, as in Unity. Set it before an `Instantiate` in the same
method, not after it. A kinematic body has no limit.

**Kept in a field.** A field your code gives only `GetComponent<PurrRigidbody>()` is your object's body, wherever it
is given it (`rb = GetComponent<PurrRigidbody>();` in `Awake`, `if (rb == null) rb = ...`, `rb ??= ...`):

```csharp unity
public class Thruster : SimulatedIdentity
{
    public float thrust = 10;
    PurrRigidbody rb;

    void Awake() { rb = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate() => rb.AddForce(Vector3.forward * thrust);
}
```

A public or `[SerializeField]` field the Inspector may give another object's body: give it your own in `Awake` or
`Start`, or in an `[On<Events.EarlySpawned>]` or `[On<Events.Spawned>]` method, as a statement of its own
(`rb = GetComponent<PurrRigidbody>();`), or keep it out of the Inspector. Otherwise the build refuses it where your
simulated code uses it (PCS0533).

**Another object's `PurrRigidbody`** is a reference to that object, as a field of another simulated class's type is:
a `public PurrRigidbody target;` the Inspector fills, or one your code asks for, kept in a field or a local:

| The body of | Is |
|---|---|
| Another object | `other.GetComponent<PurrRigidbody>()` |
| What touched, in `OnCollisionEnter(Collision collision)` | `collision.gameObject.GetComponent<PurrRigidbody>()` |
| What a ray met | `hit.transform.GetComponent<PurrRigidbody>()` |
| The body a collider is on, its own object's or one above it (a trigger's `other`, an overlap's, `hit.collider`) | `other.GetComponentInParent<PurrRigidbody>()` |

Test it against `null` (scenery has no `PurrRigidbody`), read its members (`target.mass`), and push it:

```csharp unity
public class Puller : SimulatedIdentity
{
    public PurrRigidbody target;

    [Simulate]
    void Pull()
    {
        if (target != null)
            target.AddForce(Vector3.left * 3, ForceMode.Impulse);
    }
}
```

If you’re looking for a body in a loop, start with `PurrRigidbody ahead = default;`. Assign
`ahead = other.GetComponent<PurrRigidbody>();` when you find the object, then test `ahead != null` after the loop.
The same rule applies to `PurrRigidbody2D`. Assigning `null` to a body reference gives PCS0103.

A change to another object's body is a statement of its own (`target.useGravity = false;`, not inside a larger
expression). `if (other.TryGetComponent(out PurrRigidbody body)) ...` finds it and tests it in one line.
`GetComponentInParent<PurrRigidbody>()` of a collider is the body it is on; of any other object it is the nearest body from that object up, as in Unity. A method that reads a
`PurrRigidbody` and changes one through a reference keeps to one thread, since the two may be one object, and the
build says so where it costs (PCS0902). Read the body as the tick started instead,
`target.Previous()`, and the method keeps its threads: no method of the tick changes what is read through it, so
there is nothing to wait for. A body made this tick has none (`target.Previous() == null`), and it can't be changed
itself (PCS0528). A `PurrRigidbody2D` has it too.

```csharp unity
public class Lifter : SimulatedIdentity
{
    public PurrRigidbody target;

    [Simulate]
    void Lift()
    {
        if (target == null || target.Previous() == null)
            return;
        float weight = target.Previous().mass;   // the body's values as the tick started: no wait for its writers
        target.AddForce(Vector3.up * weight);
    }
}
```

The code that makes an object can use its body at once, and keep it in a field: `puck = made.GetComponent<PurrRigidbody>();`
right after `Instantiate`, then `puck.isKinematic = true;` ([Spawning](spawning.md) has the whole class). It is `null` for a
prefab with no `PurrRigidbody`. A method that sets the new body's values on the lines right after `Instantiate` keeps its
threads. One that pushes it, or changes it further down, runs on one thread.

### Unity's own `Rigidbody` and joints in simulated code

Unity's `Rigidbody` and joints are the bodies and joints of Unity's own physics, which the match doesn't have, and
nothing turns one into the package's but that right-click. Simulated code that names one, or reaches one through a
member of Unity's, is refused with the line to write:

| You wrote | Write instead |
|---|---|
| `GetComponent<Rigidbody>()`, and `GetComponentInParent`, `GetComponentInChildren`, `TryGetComponent`, `AddComponent`, `FindObjectsOfType` of it (PCS0510) | `GetComponent<PurrRigidbody>()` |
| A field, a local or a parameter of type `Rigidbody`, `new Rigidbody()`, `typeof(Rigidbody)` (PCS0533) | `PurrRigidbody` |
| `HingeJoint`, `FixedJoint`, `SpringJoint`, `CharacterJoint`, `ConfigurableJoint`, the same ways (PCS0510, PCS0533) | `PurrHingeJoint` and the others: `GetComponent<PurrHingeJoint>()` |
| `WheelCollider`, the same ways (PCS0510, PCS0533) | `PurrWheelCollider` ([Cars and wheels](cars.md)) |
| `collision.rigidbody`, `collision.body` (PCS0533) | `collision.gameObject.GetComponent<PurrRigidbody>()` |
| `hit.rigidbody` (PCS0533) | `hit.transform.GetComponent<PurrRigidbody>()` |
| `other.attachedRigidbody`, of any collider (PCS0533) | `other.GetComponentInParent<PurrRigidbody>()` |
| `collision.thisRigidbody` and its velocities (PCS0533) | `GetComponent<PurrRigidbody>()`: it is this object's own |

Each is said once, where the value is declared: a `Rigidbody rb;` field is refused at the field, and the lines that
use `rb` say nothing more. A `[View]` method and a `View(() => ...)` are plain C#, this machine's own, where a
`Rigidbody` is Unity's: a `public Rigidbody shown;` field that only such code names is Unity's own, and
`shown.AddForce(...)` there pushes it as in any Unity script.

## A body sent to a place

`rb.MovePosition(p)`, `rb.MoveRotation(q)` and `rb.Move(p, q)` in a `[Simulate]` method (or `FixedUpdate`) send the
object's own `PurrRigidbody` where Unity sends it:

```csharp unity
public class Platform : SimulatedIdentity
{
    PurrRigidbody rb;
    void Awake() => rb = GetComponent<PurrRigidbody>();

    [Simulate]
    void FixedUpdate() => rb.MovePosition(rb.position + Vector3.right * 2.5f * Match.fixedDeltaTime);
}
```

- **A kinematic body goes there over the tick's step**, as fast as that takes, so what rides it goes with it and what
  is in its way is pushed. After the step it is exactly where it was sent.
- **Its `linearVelocity` and `angularVelocity` say how fast it went there**, as Unity's do, so a player on a platform can
  add the platform's. After a tick that sends it nowhere they are 0.
- **Let go (`isKinematic = false`), it flies on at that speed**, as Unity's does: what a hand carries is thrown as fast as
  the hand moved.
- **A dynamic body is put there as the step starts**, as Unity puts one, keeping its velocity.
- A `MovePosition` and a `MoveRotation` in one tick are one move; the last of each wins.
- The method runs before the step, as `FixedUpdate` runs before PhysX's, so the body is there after this tick.
- **Another object's body** is sent the same way: `public PurrRigidbody lift;` and `lift.MovePosition(p)`.
- The build gives each object of the class a small record of where it is sent, from the start, so sending costs
  nothing more than setting a value. Where your code sends another object's body, or sets its `constraints`, every
  body of the game has one, since any may be the one: about a thousandth of a millisecond a tick for a thousand
  bodies. A game that does neither pays nothing.

:::

:::unity unreal
## A blast
:::

:::unity
`rb.AddExplosionForce` pushes a body away from a blast as Unity 6 pushes it, on what an overlap finds or on any body
your code holds:

```csharp unity
public class Barrel : SimulatedIdentity
{
    public float force = 700, radius = 6, upwards = 1.5f;
    public bool lit;

    [Simulate]
    void Explode()
    {
        if (!lit) return;
        foreach (Collider hit in Physics.OverlapSphere(transform.position, radius))
        {
            PurrRigidbody body = hit.GetComponent<PurrRigidbody>();
            if (body != null)
                body.AddExplosionForce(force, transform.position, radius, upwards);
        }
        lit = false;
    }
}
```

- **The push is Unity's**: its strength falls off with the distance from the blast to the nearest point of the box
  around the body's colliders, it is given at that point (so it turns the body about its center of mass), and the
  upward modifier sees the blast that much lower.
- `rb.AddForceAtPosition(force, point)` pushes at a point and turns the body about its center of mass, in every
  `ForceMode`. `rb.GetPointVelocity(point)` and `rb.GetRelativePointVelocity(point)` say how fast a point that turns
  with the body goes; `rb.ClosestPointOnBounds(point)` gives the nearest point of the box around its colliders.
- `rb.centerOfMass` and `rb.worldCenterOfMass` read where the colliders center the body's weight (or where your code
  set it), as Unity's do, from the object's `Start` on. A body made kinematic keeps the center it had; one that is
  kinematic from the start has it at its own position.
- Each answers from the physics as the last step left it, as a query does, and the method runs before the step: what
  it pushes moves in this tick's step.
- Another object's body (one found by an overlap, what touched, a field) is pushed as your own is: nothing is
  set up for it in the build.
:::

:::unreal
`AddRadialImpulse` pushes a body away from a blast, on what an overlap finds or on any body your code holds:

```cpp
UCLASS()
class ABarrel : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Strength = 60000;     // kilogram centimeters a second: 600 newton seconds
	UPROPERTY(EditAnywhere) float Radius = 600;
	UPROPERTY() bool bLit = false;

	SIMULATE() void Explode()
	{
		if (!bLit) return;
		TArray<ASimulatedActor*> Near;
		Match::SphereOverlapActors(Near, GetActorLocation(), Radius, this);
		for (ASimulatedActor* Each : Near)
			if (UPurrBodyComponent* Hit = Each->FindComponentByClass<UPurrBodyComponent>())
				Hit->AddRadialImpulse(GetActorLocation(), Radius, Strength, RIF_Linear);
		Destroy();
	}
};
```

- `RIF_Linear` is weaker the farther the body's center of mass is, and `RIF_Constant` as strong everywhere in the
  Radius; with `bVelChange` the Strength is a speed, whatever the body weighs. `AddRadialForce` does the same for this
  tick, called each tick it pushes (a black hole is a Strength under 0).
- `AddImpulseAtLocation(Impulse, Location)` and `AddForceAtLocation` push at a point of the level and turn the body about
  its center of mass. `GetPhysicsLinearVelocityAtPoint(Point)` says how fast a point that turns with it goes.
- `GetCenterOfMass()` is where its weight is centered. **Center Of Mass Offset** in the Purr Body's Details moves that, in
  the Actor's own axes, and so does `SetCenterOfMass`: lower, and a car tips over less. It and `GetMass()` answer for a
  body that doesn't simulate too.
- Each answers from the physics as the last step left it, and the method runs before the step: what it pushes moves in
  this tick's step.
- In a Blueprint they're nodes of the Purr Body, by the same names.
:::

:::unity
## A list of bodies

A simulated class can keep other objects' bodies in a `List<PurrRigidbody>` or a `PurrRigidbody[]`, fill it from a
search of the scene or from its messages, and push what it keeps:

```csharp unity
using System.Collections.Generic;

public class Magnet : SimulatedIdentity
{
    public float strength = 50f;
    public string affectedTag = "Metal";
    readonly List<PurrRigidbody> bodies = new List<PurrRigidbody>();

    [On<Events.Spawned>]
    void OnSpawned()
    {
        foreach (PurrRigidbody rb in FindObjectsByType<PurrRigidbody>(FindObjectsSortMode.None))
            if (rb.CompareTag(affectedTag))
                bodies.Add(rb);
    }

    [Simulate]
    void FixedUpdate()
    {
        for (int i = bodies.Count - 1; i >= 0; i--)
        {
            PurrRigidbody rb = bodies[i];
            if (rb == null) { bodies.RemoveAt(i); continue; }
            Vector3 offset = transform.position - rb.transform.position;
            rb.AddForce(offset.normalized * strength / offset.sqrMagnitude);
        }
    }
}
```

- `FindObjectsByType<PurrRigidbody>(FindObjectsSortMode.None)` (and the older `FindObjectsOfType`) finds every body
  that isn't scenery, kinematic ones too, as Unity's does; `.Length` of it counts them without making a list, and
  `FindObjectOfType<PurrRigidbody>()` finds one. The search goes through every body each time: search once, as the
  object is spawned, as above, rather than every tick. On Unity 6000.5 and newer, leave out
  `FindObjectsSortMode.None`: the form with it is deprecated there and gives a warning.
- A body that is destroyed is `null` in the list, as in Unity.
- A trigger can keep what is in it: `inside.Add(other.GetComponentInParent<PurrRigidbody>())` in `OnTriggerEnter`,
  `inside.Remove(other.GetComponentInParent<PurrRigidbody>())` in `OnTriggerExit`, and a `foreach` over `inside` in
  `FixedUpdate`.
:::

## Joints

A joint holds two bodies to each other, or a body to the world: a weld, a hinge, a slider, a ball joint, a spring, a
rope. Its anchors are where the scene has them as the game starts, and its angles count from there, and it says
whether the two bodies it joins touch each other. A joint can **break** past
a force or a torque: the step it breaks in holds, the next holds nothing, and it is heard, on every machine, in the
tick it breaks.

:::godot godot-csharp web unreal
Both bodies it joined hear it, each with the other, and with the force and torque it was itself held by.
:::

```csharp unity
public class Chain : SimulatedIdentity
{
    public bool snapped;
    public float held;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j)
    {
        snapped = true;
        held = j.force.magnitude;
    }
}
```

```gdscript godot file=chain.gd
class_name Chain
extends SimulatedRigidBody3D

var snapped := false
var held := 0.0


#@on(joint_broke)
func _on_joint_broke(_other: Node3D, force: Vector3, _torque: Vector3) -> void:
	snapped = true
	held = force.length()
```

```csharp godot-csharp file=Chain.cs
public partial class Chain : SimulatedRigidBody3D
{
    public bool Snapped;
    public float Held;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke e)
    {
        Snapped = true;
        Held = e.Force.Length();
    }
}
```

```ts web
import { defineEntity, Events, on, Physics3D, Simulated, Vec3, type f32 } from "@purrnet/cheetah";

export class ChainState extends Simulated {
    snapped = false;
    held: f32 = 0;

    @on(Physics3D.JointBroke) broke(j: Physics3D.JointBroke) {
        this.snapped = true;
        this.held = j.force.length();
    }
}

export const Post = defineEntity({
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(0.3, 1.5, 0.3) }),
});

export const Door = defineEntity({
    chain: ChainState,
    body: new Physics3D.Body(),
    box: new Physics3D.BoxCollider({ size: new Vec3(1.2, 1, 0.2) }),
});

export class Hall extends Simulated {
    @on(Events.Started) static build() {
        const post = Post.spawn({ position: new Vec3(14, 5, 0) });
        const door = Door.spawn({ position: new Vec3(14.75, 5, 0) });
        Physics3D.hingeJoint(post, door, {
            anchorB: new Vec3(-0.75, 0, 0),
            enableLimit: true, lowerAngle: -0.5, upperAngle: 0.5,
            breakForce: 50,
        });
    }
}
```

```cpp unreal
UCLASS()
class AChain : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() bool bSnapped = false;
	UPROPERTY() float Held = 0;

	ON(ConstraintBroken) void Snap(const FConstraintBroken& Broken)
	{
		bSnapped = true;
		Held = Broken.Force.Size();
	}
};
```

:::unity
The package's `PurrFixedJoint`, `PurrHingeJoint`, `PurrSpringJoint`, `PurrCharacterJoint` and `PurrConfigurableJoint`
(Add Component > PurrNet Cheetah > Purr Hinge Joint and the others; adding one adds a `PurrRigidbody`) have the
fields of Unity's joints of their names in the Inspector. One on an object with a `PurrRigidbody` joins that body to
its **Connected Body** (another object's `PurrRigidbody`), or to the world where it has none, by the simulation's
joint that does what Unity's does. Its anchors are where Unity has them as the game starts (with **Auto Configure
Connected Anchor**, where the object's **Anchor** is; without it, at the **Connected Anchor**), and its angles count
from there, as Unity's do. Unity's own joints hold bodies of Unity's own and aren't read: the right-click above makes
a rig of them the package's.

| The joint | In the simulation |
|---|---|
| `PurrFixedJoint` | A weld: the two keep where they are of each other |
| `PurrHingeJoint` | A hinge about its **Axis** at its **Anchor**, with its **Limits**, its **Motor** (**Target Velocity** and **Force**) and its **Spring** (**Spring**, **Damper**, **Target Position**, and **Use Acceleration**, a spring of acceleration), turning the same way round as Unity's |
| `PurrSpringJoint` | A spring between the two anchors, of its **Spring** and **Damper**, that pulls where they're further apart than **Max Distance** and its **Tolerance**, as Unity's does |
| `PurrCharacterJoint` | A ball joint that twists about its **Axis** between its **Low** and **High Twist Limit** and swings as far as its **Swing 1 Limit** any way |
| `PurrConfigurableJoint`, by its motions | All six Locked: a weld. X, Y and Z Locked: a hinge where two angular motions are Locked, about the third's axis (Angular X between its Low and High Limits, Angular Y or Z as far as its Limit either way), and else a ball joint (a cone as far as Angular Y and Z go, its twist limited unless Angular X is Free). One linear motion Free or Limited, the other five Locked: a slider along that axis, a **Linear Limit** either way. X, Y and Z Limited, the angular ones Free: a rope as long as the Linear Limit. All six Free: the two only kept from touching |
| **Enable Collision** | The two bodies touch each other, as in Unity; off, they pass through each other |
| A joint in a prefab, and an instance's change of its Connected Body | The same, each instance joined to its own bodies |

A joint whose Connected Body is kept Unity's own (`UnityOnlyPhysics`) or is inactive isn't joined, and the build says
so; so is a `PurrConfigurableJoint` of other motions, with its own and the ones it joins. **What a joint has that the
simulation doesn't carry is said when the game is built, and the rest of it joined**: a motor's **Free Spin**, the
limits' **Bounciness** and their springs (the limits are hard), what of a `PurrConfigurableJoint`'s drives isn't
carried (below), **Swap Bodies** on a joint nothing drives, the mass scales, a `PurrSpringJoint`'s **Min Distance** (it
pulls and doesn't push), a `PurrCharacterJoint` that swings further one way than the other (it swings as far as the
larger any way), a swing past 90 degrees (held to 90, the widest cone the simulation has), and limits past 178 degrees
(held to 178). A `PurrConfigurableJoint` ball joint whose Angular Y or Z Motion is Free swings freely.

**A `PurrConfigurableJoint`'s drives** move it as Unity's do: on a hinge, its **Angular X Drive** (about X) or
**Angular YZ Drive** (about Y or Z) springs it toward **Target Rotation**'s turn about that axis and its damper turns
it at **Target Angular Velocity**; on a slider, its **X**, **Y** or **Z Drive** toward **Target Position** and at
**Target Velocity**; on a ball joint, its **Angular X Drive** twists it and its **Angular YZ Drive** swings it toward
**Target Rotation** and at **Target Angular Velocity**. In **Slerp** mode the **Slerp Drive** does a hinge's or a
ball's. Each pulls with Unity's spring, damper and **Maximum Force** whatever the bodies weigh, **Use Acceleration**
too, a damper alone damps, and the targets turn the same way as Unity's (the object goes the other way from a target, as in
Unity, and as given with **Swap Bodies**). The same drives and targets are read and set from simulated code:

```csharp unity
public class Arm : SimulatedIdentity
{
    public float angle;

    [Simulate]
    void Drive()
    {
        var joint = GetComponent<PurrConfigurableJoint>();
        joint.angularXDrive = new JointDrive { positionSpring = 500, positionDamper = 30, maximumForce = 1000 };
        joint.targetRotation = Quaternion.Euler(angle, 0, 0);
    }
}
```

What isn't carried is said when the game is built, and the rest driven: a weld's, a rope's or a free joint's drives,
a ball's **Angular X Drive** and **Angular YZ Drive** with **Use Acceleration** on in one alone (the YZ one's is
both's), and **Configured In World Space** (the targets stay in the joint's axes). A drive whose **Maximum Force** is 0
does nothing, as in Unity. In code, a drive or target is set whole, in a statement of its own.

**A joint breaks** when its force exceeds **Break Force** (newtons) or its torque exceeds **Break Torque**
(newton metres). The first five steps that solve a new joint let it settle before either limit applies. What a motor, a
hinge's spring or a drive gives doesn't count, as in Unity: a limit and a locked axis break a joint, and so does the spring
of a `PurrSpringJoint`.
The joint's object hears `Events.JointBroke` (above). `j.force` is the force averaged over the whole physics step and `j.force.magnitude` its
length, what Unity hands `OnJointBreak`, whichever limit broke it; `j.torque` is the torque, `j.joint` the joint that
broke and `j.other` the object it joined this one to. Unity's own `OnJointBreak(float breakForce)` marked
`[On<Events.JointBroke>]` runs the same, and the build says so (PCS0584): its quick fix writes it as `OnJointBroke`,
with `float breakForce = j.force.magnitude;` as its first line where it reads the force. A method that only shows the
break (a sound) is `[On<Events.JointBroke>, Local] void OnJointBreak(float breakForce)`. Unity's own physics never
breaks a simulated joint, so an unmarked `OnJointBreak` never runs: the build warns of it (PCS0909), and the quick fix
writes the form.

**Choose the tick rate before tuning joints.** A weld holding 1 kg still under normal gravity carries 9.81 N.
If it stops that mass moving down at 1 m/s in one step, the extra force is 1 N·s divided by the step duration.
At 50 Hz the total is 59.81 N. At 60 Hz it's 69.81 N, enough to snap a settled weld rated at 65 N.
Changing the rate can also change when bodies make contact and how a chain of joints shares a load.

For a bridge, leave both limits infinite and track each plank's peak in `[Simulate]` with
`peak = Mathf.Max(peak, joint.currentForce.magnitude);` using a `float` field starting at zero.
Reset it before each crossing. If safe loads peak at 24,000 N and overloads reach 40,000 N, try
`joint.breakForce = 32000f;`. Check `joint.currentTorque.magnitude` separately. Repeat with the same inputs
on the same ticks whenever you change the rate, then vary the truck's arrival tick to catch other impacts.

With a finite limit, the joint is gone before the next `[Simulate]` can read `currentForce` for
the step that broke it. Include `j.force.magnitude` from `Events.JointBroke` in your peak.

### Joints in simulated code

In a `[Simulate]` method, `GetComponent<PurrHingeJoint>()` is the object's first hinge, the scene's or one your code
added, and `GetComponent<PurrJoint>()` its first joint of any kind. It is `null` where the object has none, and once
the joint broke or was destroyed.

Plain C# and PlayMode tests calling Unity's `GetComponent` on the GameObject can still find the
scene component after the match destroys the joint. Adding a joint in simulated code creates
no Unity component, so Unity's lookup misses it even while it holds. To display or test whether the joint is
still attached, store the result of the simulated lookup in a simulated field and read that field.

Read and change the joint in simulation as in this example.

```csharp unity
public class Swing : SimulatedIdentity
{
    [Simulate]
    void Turn()
    {
        var hinge = GetComponent<PurrHingeJoint>();
        if (hinge == null)
            return;
        if (hinge.angle > 25)
        {
            var motor = hinge.motor;
            motor.targetVelocity = -90;
            hinge.motor = motor;
        }
    }
}
```

`gameObject.AddComponent<PurrFixedJoint>()`, `<PurrHingeJoint>()`, `<PurrSpringJoint>()` and `<PurrCharacterJoint>()`
add one with Unity's defaults, and the lines right after it that set it are what it's made with:

```csharp unity
public class Sticky : SimulatedIdentity
{
    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        var body = collision.gameObject.GetComponent<PurrRigidbody>();
        if (body == null || GetComponent<PurrFixedJoint>() != null)
            return;
        var weld = gameObject.AddComponent<PurrFixedJoint>();
        weld.connectedBody = body;
        weld.breakForce = 1000;
    }
}
```

The code that adds a joint can use it at once: any later line can read it, set it, or find it with
`GetComponent<PurrFixedJoint>()`. The rest of the match has it from the end of the tick, when it starts to hold.
`Destroy(joint)` takes it away at the end of the tick. A joint kept in a field (`PurrHingeJoint door;`, private or
`[NonSerialized]`) is the match's like any field: a snapshot, a rollback and a player who joins have it.

| Member | In the simulation |
|---|---|
| `connectedBody` | The body it holds its object to, `null` for the world. Set, the joint holds the two from where they are now, and its angle counts from there; a destroyed body, or the object's own, joins it to the world |
| `anchor`, `connectedAnchor`, `autoConfigureConnectedAnchor`, `axis` | As Unity's: set, the joint's frames move, from where the bodies are now |
| `breakForce`, `breakTorque`, `currentForce`, `currentTorque` | As Unity's, measured over the physics step (A joint breaks, above). A game whose code reads or sets them has every joint measured |
| `enableCollision` | As Unity's |
| A `PurrHingeJoint`'s `angle`, `velocity`, `useLimits`, `limits`, `useMotor`, `motor` | In degrees and degrees a second, as Unity's |
| A `PurrHingeJoint`'s `useSpring`, `spring`, `useAcceleration` | As Unity's: a stiffness in newton meters a radian (radians a second squared a radian with `useAcceleration`), a damper, a target in degrees (Springs, below) |
| A `PurrSpringJoint`'s `spring`, `damper`, `minDistance`, `maxDistance`, `tolerance` | As Unity's: it pulls where the anchors are further apart than Max Distance and its Tolerance (Springs, below) |
| A `PurrCharacterJoint`'s `swingAxis`, `lowTwistLimit`, `highTwistLimit`, `swing1Limit`, `swing2Limit` | As Unity's; the swing is one cone (below) |
| `JointLimits`, `JointMotor`, `JointSpring`, `SoftJointLimit` and the other values | Made, read and set as in Unity |

**Springs.** A spring is set as in Unity, in Unity's numbers, and read back as set:

```csharp unity
public class Spinner : SimulatedIdentity
{
    [On<Events.Spawned>]
    void OnSpawned()
    {
        var hinge = gameObject.AddComponent<PurrHingeJoint>();
        hinge.axis = Vector3.up;
        hinge.useSpring = true;
        hinge.spring = new JointSpring { spring = 20, damper = 3, targetPosition = 45 };
    }
}
```

A spring pulls with Unity's stiffness and damper whatever the bodies weigh, so a body whose `mass` your code changes is
sprung by its new mass. A hinge's `useAcceleration` (**Use Acceleration** in the
Inspector) makes its spring one of acceleration, as in Unity: it springs the same whatever the bodies weigh (its motor
is untouched, as Unity's is). A game whose code reads or sets a spring, or adds a `PurrSpringJoint`, has every hinge
and `PurrSpringJoint` carry Unity's numbers of its spring.

A `PurrConfigurableJoint`'s drives and their targets are reached from code (above); its other members and
`AddComponent<PurrConfigurableJoint>()` aren't yet: its motions are baked as the game is built. Set them in the
Inspector, or on a prefab that's spawned. A joint in a field the Inspector shows isn't taken yet either: keep it
private and set it as the object spawns
(`[On<Events.EarlySpawned>] void OnEarlySpawned() { door = GetComponent<PurrHingeJoint>(); }`). The build says each,
with what to write.
:::

:::godot godot-csharp
Add Godot's joints to your scene as usual. Node A and Node B are the two bodies (one left empty joins the other to the
world), and the joint's place and turn are its anchor, so its angle is 0 where the scene has the bodies. **Exclude
Nodes From Collision** off lets the two touch each other:

| Joint | In the match |
|---|---|
| `PinJoint3D` | A ball joint |
| `HingeJoint3D` | A hinge about the joint's z, as Godot's, with **Use Limit** (Lower and Upper) and its **Motor** |
| `SliderJoint3D` | A slider along the joint's x, within its linear limits; its angular limits (0 and 0) hold its turn |
| `ConeTwistJoint3D` | A ball joint swinging as far as its **Swing Span**, 90 degrees at most (180 is free), and twisting within its **Twist Span** where that's under 180 degrees |
| `Generic6DOFJoint3D` | Lock every axis for a weld, free one angular axis for a hinge or one linear axis for a slider, or free all three angular axes without limits, springs or motors for a ball joint. An axis is locked when its limit is on and Lower is at least Upper. A hinge or slider uses the free axis's limit, spring (Stiffness, Damping, Equilibrium Point), motor and, with Jolt, its **Drive**'s limit (Godot 4.8) |

### A swinging crane

Under an unrotated `SimulatedIdentity` root, place a static **Mast**, a rigid **Boom** extending from the mast,
and a rigid **Hook** hanging from the boom's tip. Give each a collision shape. Add two joints as
siblings of the bodies and set these Inspector values.

| Joint | Node A | Node B | Position and settings |
|---|---|---|---|
| `HingeJoint3D` | Mast | Boom | At the pivot on top of the mast. Set **Rotation** to (−90°, 0°, 0°) so local +Z points along world +Y. Enable **Use Limit**, set **Lower** to −75° and **Upper** to 75° |
| `PinJoint3D` | Boom | Hook | At the attachment point on the tip. The hook can swing freely about that point |

The boom's starting direction is zero. In a saved `.tscn` the limits are radians, so the same hinge has
`angular_limit/enable = true`, `angular_limit/lower = -1.309` and `angular_limit/upper = 1.309`.

For a steady drive, enable the hinge's **Motor**. The match uses **Target Velocity** as the target
angular speed in radians per second and **Max Impulse** as its torque cap. For player control, leave
the motor off and set the boom's angular velocity in its simulated tick before physics. Use
`angular_velocity = Vector3.UP * speed` in GDScript or `AngularVelocity = Vector3.Up * speed;` in C#.
A negative speed reverses the turn. The hinge limits still apply.

### Joints during play

The build reads joints and their settings from the scene. To spawn a crane during play, instantiate
a packed scene containing its bodies and joints. Free the scene root to remove the assembly.

A joint goes with the simulated node it's under. To cut a rope, put its joint under a node of its own, such as a `Node3D`
with a simulated script, and free that node: what hung from it falls. One under a body it joins goes with that body alone,
and a `RigidBody3D` isn't freed with what it's under, except with the root of a scene your code made: free the body itself.
In a C# match with [`shards`](settings.md), a joint goes with no node. Other than that, simulated code can't add or remove a
single joint between existing bodies, retarget it or change its motor.

For a joint that breaks, or that welds two bodies, add a `PurrJoint3D` child to the joint and set its **Break Force**
(newtons), **Break Torque** (newton meters) or **Fixed** (the joint made fully rigid). The bodies in **Node A** and
**Node B** both hear the break, in GDScript by `#@on(joint_broke)` (its function takes `other, force, torque`, on a
`SimulatedRigidBody3D` or `SimulatedAnimatableBody3D`), in C# by `[On<Events.JointBroke>]` (`e.Joint`, `e.Other`,
`e.Force`, `e.Torque`). `other` is the body on the joint's other side.
For a breakable joint anchored to the world, leave A empty.

Both builders refuse a `Generic6DOFJoint3D` with an unsupported combination of free axes or a spring
without a moving body, and any joint's limit whose lower is above its upper (PGD0075). Lock the extra axes, connect
the spring to a rigid body or swap the two limits. For PGD0076,
check that each nonempty Node A or Node B points to a physics body in the same scene.
:::

:::godot
GDScript also reports PGD0075 for an unsupported joint class or a slider whose angular limits let it turn.
:::

:::web
`Physics3D.distanceJoint`, `hingeJoint`, `sliderJoint`, `ballJoint`, `fixedJoint` and `wheelJoint` join two entities
(or an entity's body and a static one) in simulated code, and `Physics3D.ignoreCollision(a, b)` keeps two bodies from
touching. Each takes `anchorA` and `anchorB` (in each body's own space), `rotationA`, `rotationB`, `collideConnected`,
`breakForce` and `breakTorque` (0, the default, never breaks), and its own limits, springs (`hertz`, `dampingRatio`)
and motor (`enableMotor`, `motorSpeed`, `maxMotorTorque` or `maxMotorForce`). Angles are in radians.
:::

:::unreal
Joints are Unreal's **Physics Constraints**: a Physics Constraint Actor of the level, or the component on any Actor, one your
code spawns too. An end left empty is held to the world. What its limits leave free says what it is:

| Free or limited | The joint |
|---|---|
| nothing | a weld |
| one Angular Limit | a hinge |
| one Linear Limit | a slider |
| all three Angular Limits | a ball joint, its swings a round cone of 90 degrees at most |
| everything | none: the two only pass through each other |

**Disable Collision** and the **Linear** and **Angular Breakable** thresholds go with it. `ON(ConstraintBroken)` is heard
by both Actors, each with the `Other` (null for the world) and the `Force` and `Torque` it was held by. In a Blueprint it
is **On Constraint Broken (Simulated)**.

**Motors** go as Unreal's do: a **Position Target** pulls by its **Strength** and a **Velocity Target** by its
**Damping**, with a **Max Force** at the most (0 is no limit), on the axis the constraint leaves free. A door that opens
itself is a hinge about Z (Swing 1 free, the rest locked) with its Angular Motor in **Twist and Swing**, Swing's Target
Orientation on, and a yaw of 90 as the target.

Simulated code holds things, drives them and lets go of them by the component's own functions, and so does a simulated
graph by its nodes. `SetConstrainedComponents` holds two Actors as they are at that line, from where the constraint is:

```cpp unreal
UCLASS()
class AWinch : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Hook;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Rope;   // #include "PhysicsEngine/PhysicsConstraintComponent.h"
	UPROPERTY() TObjectPtr<AChain> Load;

	COMMAND(WithOwnership) void Grab()
	{
		if (!Load) return;
		Rope->SetWorldLocation((GetActorLocation() + Load->GetActorLocation()) / 2);
		Rope->SetConstrainedComponents(Cast<UPrimitiveComponent>(Load->GetRootComponent()), NAME_None, Hook, NAME_None);
		Rope->SetLinearBreakable(true, 5000000);
	}

	COMMAND(WithOwnership) void Drop() { Rope->BreakConstraint(); }
};
```

A `nullptr` in place of either is the one it had, as in Unreal, or the world once that's destroyed. An Actor is there until
the tick that destroys it ends, so the code that destroys a hook ties its load to the world in the next one.

Limits (`SetAngularSwing1Limit(ACM_Limited, 45)`), motors (`SetAngularVelocityTarget`, `SetAngularDriveParams`) and what
it breaks at change the same way, and `GetCurrentSwing1`, `GetConstraintForce` and `IsBroken` read it, with Unreal's
numbers: `GetConstraintForce` is the force times a tick's length, where a threshold is the force itself. Before code
drives a hinge it calls `SetAngularDriveMode(EAngularDriveMode::TwistAndSwing)`: Unreal's default, SLERP, turns only a ball
joint, and the match says when a motor turns nothing. Read angles and forces in
simulated code and keep in a `UPROPERTY` what your `Tick` shows: Unreal's own physics holds nothing on this machine, so its
`OnConstraintBroken` never comes there either.

The match has no joint for other mixes (two swings that differ, a slide with a turn) and says so for each. A soft limit is
held as a hard one.
:::

## Queries

Simulated code asks the match's physics what is where: a ray, a cast of a shape along a way, an overlap of a shape at
a place. A query answers from the world as the last physics step left it, the same on every machine. Ask in simulated
code: what a plain script asks is this machine's own.

```csharp unity
public class Stomper : SimulatedIdentity
{
    public LayerMask groundLayers;
    public bool grounded, stomped;

    [Simulate]
    void Look()
    {
        grounded = Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 1.1f, groundLayers);
        if (grounded && hit.collider.GetComponent<Crate>() != null)
            stomped = true;
    }
}
```

```gdscript godot file=stomper.gd
class_name Stomper
extends SimulatedRigidBody3D

var grounded := false
var stomped := false


#@simulate
func _look(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var query := PhysicsRayQueryParameters3D.create(position, position + Vector3.DOWN * 1.1, 1)
	query.exclude = [self]
	var hit := space.intersect_ray(query)
	grounded = not hit.is_empty()
	if grounded and hit.collider is Crate:
		stomped = true
```

```csharp godot-csharp file=Stomper.cs
public partial class Stomper : SimulatedRigidBody3D
{
    public bool Grounded;

    [Simulate]
    void Look()
    {
        var space = GetWorld3D().DirectSpaceState;
        var query = PhysicsRayQueryParameters3D.Create(Position, Position + Vector3.Down * 1.1f);
        var hit = space.IntersectRay(query);
        Grounded = hit.Count > 0;
    }
}
```

```ts web
import { after, Physics3D, simulate, Simulated, Stages, Vec3 } from "@purrnet/cheetah";

export class Stomper extends Simulated {
    grounded = false;

    @simulate @after(Stages.Physics) look(body: Physics3D.Body) {
        const from = body.position;
        const hit = Physics3D.raycast(from, from.add(new Vec3(0, -1.1, 0)), { ignore: this, mask: 1 });
        this.grounded = hit !== null;
    }
}
```

```cpp unreal
UCLASS()
class AStomper : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() bool bGrounded = false;
	UPROPERTY() bool bStomped = false;

	SIMULATE() void Look()
	{
		FHitResult Hit;
		const FVector At = GetActorLocation();
		bGrounded = Match::LineTrace(Hit, At, At - FVector(0, 0, 110), this, ECC_WorldStatic);
		if (bGrounded && Cast<ACrate>(Hit.GetActor()))
			bStomped = true;
	}
};
```

:::unity
In a `[Simulate]` method, `Physics` asks the simulation's physics.

**Taken, in every overload:** `Raycast`, `RaycastAll`, `Linecast`, `SphereCast`, `BoxCast`, `CapsuleCast` and their
`All` and `NonAlloc` forms (An array a NonAlloc query fills, below), `OverlapSphere`, `OverlapBox`, `OverlapCapsule`
and their `NonAlloc` forms, `CheckSphere`, `CheckBox`, `CheckCapsule`; a layer mask as a `LayerMask` or an `int`
(Layers, below); `QueryTriggerInteraction`; `Physics.AllLayers`, `DefaultRaycastLayers`, `IgnoreRaycastLayer`;
`Physics.gravity` and `Physics.bounceThreshold`, read and set. A `RaycastHit`'s `point`, `normal`, `distance`,
`transform` (the object of the body it hit) and `collider` (the object of the collider it hit); a `Ray`'s `origin`,
`direction` and `GetPoint`. A `Collider` a query gives is its object: `hit.collider.transform`,
`hit.collider.gameObject`, `hit.collider.GetComponent<Enemy>()` and `hit.collider == null` work as in Unity. An array
a query gives (`RaycastHit[]`, `Collider[]`) has its `Length`, its elements and `foreach`.

**A second collider of one kind on an object** (an L's second box) is a collider of its own, as in Unity:
`hit.collider == other` tells the two apart, and its `gameObject`, `transform`, `GetComponent` and `CompareTag` are its
object's.

**Refused, PCS0533, each with what to write:**

| You wrote | Write instead |
|---|---|
| A `QueryTriggerInteraction` kept in a variable | Say it in the call: `QueryTriggerInteraction.Ignore` |
| `Physics.queriesHitTriggers` | `QueryTriggerInteraction.Ignore` in each query that should pass triggers by |
| `hit.textureCoord`, `barycentricCoordinate`, `triangleIndex`, `lightmapCoord` | `hit.point` and `hit.normal` |
| `ClosestPoint`, `ClosestPointOnBounds`, `collider.Raycast` | Not carried yet: `Physics.Raycast` meets the first collider of all |
| `Physics.IgnoreCollision`, `IgnoreLayerCollision` | Put the objects on layers that don't meet in the Layer Collision Matrix (Project Settings > Physics) |
| `Physics.ClosestPoint`, `ComputePenetration` | `CheckSphere`, `CheckBox`, `CheckCapsule` say whether shapes overlap |
| `Physics.Simulate`, `SyncTransforms`, `autoSimulation`, the solver settings | Nothing: the simulation steps its physics every tick itself |

An operator or constant initializer that asks `Physics` is refused (PCS0521): ask in a method or property of your
simulated class.

**Plain C# asks Unity's physics, not the simulation's.** `Physics.Raycast` in `Update` or a button's method is
Unity's own. It meets the level's colliders (scenery), and a simulated body's where the runner's **Physics Mirror** is
When Asked ([What Unity sees of the simulation's objects](#what-unity-sees-of-the-simulations-objects), below). Use it
for what only shows (aiming a cursor, a hover outline). What decides the game asks in a `[Simulate]` method.

### An array a NonAlloc query fills

A query's `NonAlloc` form fills an array your class keeps and returns how many it found. Read the array below the
call, in the same method, up to that count:

```csharp unity
public class Separation : SimulatedIdentity
{
    public float radius = 1.2f;
    public LayerMask unitLayer;
    public int near;
    static readonly Collider[] buffer = new Collider[32];

    [Simulate]
    void FixedUpdate()
    {
        near = 0;
        int count = Physics.OverlapSphereNonAlloc(transform.position, radius, buffer, unitLayer);
        for (int i = 0; i < count; i++)
        {
            Collider c = buffer[i];
            if (c.gameObject == gameObject) continue;
            near++;   // ...or push away from c.transform.position
        }
    }
}
```

- Every `NonAlloc` form of `Physics` is taken: `OverlapSphereNonAlloc`, `OverlapBoxNonAlloc`,
  `OverlapCapsuleNonAlloc`, and `RaycastNonAlloc`, `SphereCastNonAlloc`, `BoxCastNonAlloc`, `CapsuleCastNonAlloc` into
  a `RaycastHit[]`.
- The array holds what this call found, and nothing is kept in it between ticks: a field, static or not, or a local,
  works the same. Make it with its length as a number (`new Collider[32]`), and don't show it in the Inspector
  (`private`, or `static readonly`).
- It keeps as many as it's long, as Unity's does: a ray's and a cast's hits come nearest first, so a short array keeps
  the nearest (Unity's order is PhysX's, which it doesn't say).
- `buffer.Length` is the length it's made with.
- An array made in the call (`Physics.OverlapSphereNonAlloc(p, r, new Collider[1])`) works too, where only the count
  is read: the count is at most its length.
- A collider whose object is off isn't found, as in Unity.

| You wrote | Write instead |
|---|---|
| The array read in another method, or above the call | Call the query in that method, above the read; or keep what you need of it (a count, a place, an entity) in a field of its own |
| The array read below a call made under an `if` the read isn't under | The read under the same `if`, or the call outside it |
| `foreach (var c in buffer)` | `for (int i = 0; i < count; i++)`: Unity's `foreach` goes over the whole array, past what this call found to what earlier calls left |
| `buffer[0] = null`, the array handed to a method | A local of its own (`var hit = buffer[0];`); hand on the element |
| A public array, or one made with a length that isn't a number | `private static readonly Collider[] buffer = new Collider[16];` |
:::

:::godot godot-csharp
A ray is Godot's: `PhysicsRayQueryParameters3D.create(from, to[, mask])` cast by the world's
`direct_space_state.intersect_ray`, in the function that casts it. Its hit reads `position`, `normal` and `collider` (as
a key, `hit["position"]`, or an attribute), and is empty where it met nothing. Set on the query `exclude = [self]` to
pass this body, `collide_with_areas = true` to meet areas, and `hit_from_inside = true` to meet what it starts in,
there, with a normal of zero. Rays meet the front of a concave shape's and a height map's faces, never the back.
:::

:::godot-csharp
In simulated C#, check `hit.Count > 0` before reading the result of `space.IntersectRay(query)`.
Use `hit["position"].AsVector3()` for the point, `hit["normal"].AsVector3()` for the normal and
`hit["collider"].As<Node3D>()` for the node.
:::

:::godot godot-csharp
### A `RayCast3D` node

Put a `RayCast3D` under your simulated object and ask it in simulated code, as you would in Godot: by an exported field,
a list of them, or its path.

```gdscript godot file=diver.gd
class_name Diver
extends SimulatedCharacterBody3D

@export var ground_ray: RayCast3D

var grounded := false
var ground_at := Vector3.ZERO


#@simulate
func _step(delta: float) -> void:
	velocity += get_gravity() * delta
	move_and_slide()
	ground_ray.force_raycast_update()
	grounded = ground_ray.is_colliding()
	if grounded:
		ground_at = ground_ray.get_collision_point()
```

```csharp godot-csharp file=Diver.cs
public partial class Diver : SimulatedCharacterBody3D
{
    [Export] public RayCast3D GroundRay;
    public bool Grounded;
    public Vector3 GroundAt;

    [Simulate]
    void Step()
    {
        Velocity += GetGravity() * Match.DeltaTime;
        MoveAndSlide();
        GroundRay.ForceRaycastUpdate();
        Grounded = GroundRay.IsColliding();
        if (Grounded)
            GroundAt = GroundRay.GetCollisionPoint();
    }
}
```

An enabled ray looks by itself after each tick's physics. To look from where the object is now, call
`force_raycast_update()` (`ForceRaycastUpdate()` in C#): it works on a ray that isn't enabled too. The ray goes from the
object's place in the match, not from where the smoothed object is drawn. For something that falls fast, make the ray
longer than the fall of one tick.

| In a script | |
|---|---|
| `is_colliding()`, `get_collision_point()`, `get_collision_normal()`, `get_collider()` | What it met when it last looked |
| `enabled`, `target_position`, `collision_mask`, `exclude_parent`, `collide_with_areas`, `collide_with_bodies`, `hit_from_inside` | Read and set, in the Inspector or in simulated code |

`add_exception()` and the rest aren't part of the match (PGD0130; PGC0013 in C#): to pass a body by, give it a layer the
ray's `collision_mask` leaves out. An `Area3D` is met only where it's in the match: one with a simulated script, or one your
simulated code uses. `ShapeCast3D` isn't carried: ask `intersect_shape` or `cast_motion`.

### Queries with a whole shape
:::

:::godot
For a whole shape, make a `BoxShape3D`, `SphereShape3D` or `CapsuleShape3D` in the function, give it to a
`PhysicsShapeQueryParameters3D` with its `transform` (`global_transform`, or `Transform3D(Basis(), at)`), and ask
`intersect_shape` (what it overlaps: a list whose items' `collider` is the node) or, with a `motion`, `cast_motion`
(how far along it the shape goes, `[0]`). Each takes a `collision_mask` and `exclude = [self]`.

```gdscript godot file=sensor.gd
class_name Sensor
extends SimulatedRigidBody3D

var near := 0
var drop := 0.0


#@simulate
func _probe(_delta: float) -> void:
	var space := get_world_3d().direct_space_state
	var ball := SphereShape3D.new()
	ball.radius = 2.0
	var around := PhysicsShapeQueryParameters3D.new()
	around.shape = ball
	around.transform = global_transform
	around.collision_mask = 4
	around.exclude = [self]
	var crowd := space.intersect_shape(around)
	near = crowd.size()
	var fall := PhysicsShapeQueryParameters3D.new()
	fall.shape = BoxShape3D.new()
	fall.transform = Transform3D(Basis(), position)
	fall.motion = Vector3.DOWN * 4.0
	fall.exclude = [self]
	var moved := space.cast_motion(fall)
	drop = moved[0] * 4.0
```
:::

:::godot-csharp
In C# the same is `GetWorld3D().DirectSpaceState`, `PhysicsRayQueryParameters3D.Create`, `IntersectRay` (a
dictionary: `hit.Count > 0` where it met something), and for a whole shape `IntersectShape` (what it overlaps: an array
whose items' `["collider"]` is the node) and, with a `Motion`, `CastMotion` (how far along it the shape goes, `[0]`).
Make the shape (`BoxShape3D`, `SphereShape3D` or `CapsuleShape3D`) and the `PhysicsShapeQueryParameters3D` in the
method, with a `Transform` of `GlobalTransform` or `new Transform3D(Basis.Identity, at)`. Each takes a
`CollisionMask`, and `Exclude = new Godot.Collections.Array<Rid> { GetRid() }` to pass this body.

```csharp godot-csharp file=Sensor.cs
public partial class Sensor : SimulatedRigidBody3D
{
    public int Near;
    public float Drop;

    [Simulate]
    void Probe()
    {
        var space = GetWorld3D().DirectSpaceState;
        var around = new PhysicsShapeQueryParameters3D
        {
            Shape = new SphereShape3D { Radius = 2f },
            Transform = GlobalTransform,
            CollisionMask = 4,
            Exclude = new Godot.Collections.Array<Rid> { GetRid() },
        };
        var crowd = space.IntersectShape(around);
        Near = crowd.Count;
        var fall = new PhysicsShapeQueryParameters3D
        {
            Shape = new BoxShape3D(),
            Transform = new Transform3D(Basis.Identity, Position),
            Motion = Vector3.Down * 4f,
            Exclude = new Godot.Collections.Array<Rid> { GetRid() },
        };
        var moved = space.CastMotion(fall);
        Drop = moved[0] * 4f;
    }
}
```
:::

:::godot godot-csharp
**Refused, each with what to write:** a ray or shape query cast on anything but the world's space state, or with its
query made elsewhere (PGD0077, PGD0089: make the query in the function that casts it); a mask that isn't a number
written there, an `exclude` of another node, `collide_with_bodies = false`, another query
property (PGD0078); a hit's key other than `position`, `normal`, `collider`, or a hit written (PGD0079); a shape query
whose shape isn't a box, sphere or capsule made in the function, `cast_motion` with no `motion`, another transform, or
a result used for anything but `size()`, `is_empty()`, `if` and `for` (PGD0089). In C#, a query of another form is
refused with PGC0003.
:::

:::web
`Physics3D.raycast(from, to)` gives the first hit or `null`, `raycastAll` every hit nearest first, `cast(shape, from,
to)` and `castAll` sweep a `BoxCollider`, `SphereCollider` or `CapsuleCollider` along the way, `overlap(shape, at)`
gives every entity whose body the shape overlaps, and `inside(sensor)` every entity in a trigger's shapes now. A hit has
its `entity`, the `part` it met (a second collider's), `point`, `normal` and `fraction` of the way. Each takes `{
ignore, includeSensors, mask }`: `ignore: this` passes the asking entity's own body. Ask in a method after the physics
step (`@after(Stages.Physics)`) to read what this tick's step made.
:::

:::unreal
`Match::LineTrace`, `SphereTrace`, `BoxTrace` and `CapsuleTrace` stop at the first body that blocks the channel, and fill
an `FHitResult`. Each has `Multi` (what only overlaps on the way too), `ForObjects` (by kinds of object, not a channel),
and both. `SphereOverlapActors`, `BoxOverlapActors` and `CapsuleOverlapActors` find the Actors a shape meets, of the
class of the array you give them:

```cpp
UCLASS()
class ABomb : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<TObjectPtr<ACrate>> Near;

	SIMULATE() void Explode()
	{
		Match::SphereOverlapActors(Near, GetActorLocation(), 300, this);
		for (ACrate* Crate : Near)
			Crate->Body->AddImpulse((Crate->GetActorLocation() - GetActorLocation()).GetSafeNormal() * 800, true);
		Destroy();
	}
};
```

- The channel is `ECC_Visibility` where you name none. The **Pawn** preset ignores it: to hit characters, trace by
  `ECC_Pawn`, or for the object.
- The Actor you give last is passed by, or several: `{this, Shield}`, or an array of them. `Hit.GetActor()` is null for scenery.
- A channel is written out (`ECC_Pawn`, `ECC_GameTraceChannel1`), since what blocks it is worked out as the match is built.
- In a Blueprint: **Match Line Trace By Channel**, **Match Sphere Overlap Actors** and the rest, under Cheetah > Match >
  Traces, each with an array of Actors To Ignore behind its arrow. Unreal's own trace nodes ask this machine's world, and are an error in a simulated graph.
:::

### What a body would meet

Ask what an object's own body would meet if it went some way: every collider it has is moved along, turned as it is
now, and nothing in the match moves. What the body already overlaps or touches as it starts is passed by, so a body
resting on a floor can ask along it.

:::unity
`SweepTest` and `SweepTestAll` of a `PurrRigidbody` are Unity's. `SweepTest` gives the first thing met,
`SweepTestAll` everything, one hit for each collider met, nearest first:

```csharp unity
public class Dasher : SimulatedIdentity
{
    public float room;
    public int inTheWay;
    PurrRigidbody rb;

    [Simulate]
    void FixedUpdate()
    {
        rb = GetComponent<PurrRigidbody>();
        room = rb.SweepTest(transform.forward, out RaycastHit hit, 5f) ? hit.distance : 5f;
        inTheWay = rb.SweepTestAll(transform.forward, 5f, QueryTriggerInteraction.Ignore).Length;
    }
}
```

- The body meets the layers it collides with in the Layer Collision Matrix, and triggers unless you say
  `QueryTriggerInteraction.Ignore`.
- It starts from `rb.position` as it is now, one you set earlier in the tick too. A direction's length doesn't count,
  and with no distance it goes on without end.
- The body's own `MeshCollider` that isn't **Convex** isn't swept, as in Unity.
- Ask in a `[Simulate]` method. In plain C# (`Update`) a `PurrRigidbody`'s sweep meets nothing.
:::

:::godot
`test_move(from, motion)` says whether the body would meet something going along `motion` from the place `from`, and
`move_and_collide(motion, true)` (its `test_only`) gives what it would meet, a `KinematicCollision3D`, or `null`. Both
are taken of a `SimulatedRigidBody3D` and of a `SimulatedCharacterBody3D`:

```gdscript godot file=dasher.gd
class_name Dasher
extends SimulatedRigidBody3D

var grounded := false
var room := 5.0


#@simulate
func _look(_delta: float) -> void:
	grounded = test_move(global_transform, Vector3.DOWN * 0.1)
	room = 5.0
	var hit := move_and_collide(Vector3.RIGHT * 5.0, true)
	if hit:
		room = hit.get_travel().x
```
:::

:::godot-csharp
`TestMove(from, motion)` says whether the body would meet something going along `motion` from the place `from`, and
`MoveAndCollide(motion, testOnly: true)` gives what it would meet, a `KinematicCollision3D`, or `null`. Both are taken
of a `SimulatedRigidBody3D` and of a `SimulatedCharacterBody3D`:

```csharp godot-csharp file=Dasher.cs
public partial class Dasher : SimulatedRigidBody3D
{
    public bool Grounded;
    public float Room;

    [Simulate]
    void Look()
    {
        Grounded = TestMove(GlobalTransform, Vector3.Down * 0.1f);
        Room = 5f;
        var hit = MoveAndCollide(Vector3.Right * 5f, testOnly: true);
        if (hit != null) Room = hit.GetTravel().X;
    }
}
```
:::

:::godot godot-csharp
The body meets what its own **Collision Mask** has, and never an `Area3D`. Where it starts well inside something,
Godot first pushes it out; here what it's inside is passed by.
:::

:::web
`Physics3D.sweep(body, way)` gives the first hit or `null`, and `sweepAll` every hit nearest first. `way` is the
whole way, its length too:

```ts web
import { after, Physics3D, simulate, Simulated, Stages, Vec3, type f32 } from "@purrnet/cheetah";

export class Dasher extends Simulated {
    room: f32 = 5;

    @simulate @after(Stages.Physics) look(body: Physics3D.Body) {
        const hit = Physics3D.sweep(body, new Vec3(5, 0, 0));
        this.room = hit === null ? 5 : hit.fraction * 5;
    }
}
```

Its options are `{ from, rotation }` to start from another place, `includeSensors` to meet triggers,
`includeStart` to meet what it starts in, and `category` and `mask` in place of the colliders' own.
:::

:::unreal
`Match::ActorSweep(Hit, Actor, Start, End)` moves the Actor's own collision from `Start` to `End` and says whether
something stops it; `ActorSweepMulti` fills an array with everything that would, nearest first:

```cpp
UCLASS()
class ADasher : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Room = 500;

	SIMULATE() void Look()
	{
		FHitResult Hit;
		const FVector Start = GetActorLocation();
		if (Match::ActorSweep(Hit, this, Start, Start + FVector(500, 0, 0)))
			Room = Hit.Distance;
		else
			Room = 500;
	}
};
```

You name no channel: the Actor meets what its own collision responses and the other's block. What it only overlaps is
passed by. In a Blueprint: **Match Actor Sweep** and **Match Multi Actor Sweep**, under Cheetah > Match > Traces.
:::

## Layers

Each collider is on a layer and meets the layers it is set to meet; a query meets the layers its mask has. Your code
can move a body to another layer as the game runs.

```csharp unity
public class Ghost : SimulatedIdentity
{
    public int health = 3;

    [Simulate]
    void Die()
    {
        if (health <= 0)
            gameObject.layer = LayerMask.NameToLayer("Ghost"); // passes the living by, if the matrix says so
    }
}
```

```gdscript godot file=ghost.gd
class_name Ghost
extends SimulatedRigidBody3D

var health := 3


#@simulate
func _die(_delta: float) -> void:
	if health <= 0:
		collision_layer = 2
		set_collision_mask_value(1, false)   # falls through what is on layer 1
```

```csharp godot-csharp file=Ghost.cs
public partial class Ghost : SimulatedRigidBody3D
{
    public int Health = 3;

    [Simulate]
    void Die()
    {
        if (Health <= 0)
        {
            CollisionLayer = 2;
            SetCollisionMaskValue(1, false);   // falls through what is on layer 1
        }
    }
}
```

```ts web
import { defineEntity, Physics3D, Vec3 } from "@purrnet/cheetah";

// The floor meets layers 1 and 4 (mask 5): a body on layer 2 falls through it
export const Ground = defineEntity({
    body: new Physics3D.Body({ type: "static", layer: 1, mask: 5 }),
    box: new Physics3D.BoxCollider({ size: new Vec3(60, 1, 60) }),
});

export const Spirit = defineEntity({
    body: new Physics3D.Body({ layer: 2, mask: 2 }),
    box: new Physics3D.BoxCollider(),
});
```

```cpp unreal
UCLASS()
class AGhost : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Health = 3;

	SIMULATE() void Die()
	{
		if (Health <= 0)
			Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);   // passes the living by
	}
};
```

:::unity
Each collider is on its object's **Layer**, and meets what the **Layer Collision Matrix** (Project Settings > Physics)
has its layer meet, as in Unity: purr reads both when it builds the game, and warns if it can't read one of the settings
files (one with a merge conflict in it, say). In simulated code a layer is its number and a mask its bits:

```csharp unity
public class Swimmer : SimulatedIdentity
{
    public LayerMask ground; // set in the Inspector
    public bool grounded, swimming;

    [Simulate]
    void Look()
    {
        grounded = Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 1.1f, ground);
        if (grounded && hit.collider.gameObject.layer == LayerMask.NameToLayer("Water"))
            swimming = true;
    }
}
```

**Taken:** a `LayerMask` field (what the Inspector sets is what the match starts with), local or parameter, and
`mask.value`; `LayerMask.NameToLayer("Water")` and `LayerMask.GetMask("Ground", "Water")`, each name said in the call
or kept in a `const string`; `gameObject.layer` read, of this object and of another (`other.gameObject.layer`,
`hit.collider.gameObject.layer`); `Physics.GetIgnoreLayerCollision(a, b)`, which reads the project's matrix.

**`gameObject.layer` set**, of this object or another, in a statement of its own, moves the object to the layer and
every collider on it with it, which then meets what the layer's row of the matrix meets, in 3D and in 2D. A layer out
of 0 to 31 changes nothing, where Unity's gives an error. The object's own colliders are on it from the step of the
tick that sets it, so a query after that step meets them there and one before it doesn't; a second collider of a kind
on the object follows from that step or the next. A 2D object that was on Default, whose row meets every layer, is on
its new layer from the next tick's step. The GameObject Unity shows is put on that layer too, the frame the tick is
shown, so a camera's culling mask, Unity's own queries and plain C# read the layer the code gave it.

A name is looked up in your project's **Tags and Layers** when the game is built, so it costs nothing as it runs. A
name the project hasn't is -1 and no bit, as in Unity, and the build says so with a warning.

**Refused, each with what to write:**

| You wrote | Write instead |
|---|---|
| `gameObject.layer += 1`, or a set inside another expression (PCS0533) | Set it whole, in a statement of its own: `gameObject.layer = LayerMask.NameToLayer("Ghost");` |
| `LayerMask.NameToLayer(name)`, `GetMask(name)` of a name worked out as the game runs (PCS0538) | Say the name in the call, or make it a `const string`; a layer the Inspector chooses is a `LayerMask` field |
| `LayerMask.GetMask(names)` of an array (PCS0533) | Say each name in the call, `LayerMask.GetMask("Ground", "Water")` |
| `LayerMask.LayerToName` (PCS0533) | Compare numbers, `layer == LayerMask.NameToLayer("Enemy")` |
| `Physics.IgnoreLayerCollision` (PCS0533) | Set it in the Layer Collision Matrix (Project Settings > Physics) |
| `PurrRigidbody` and `Collider` **Include Layers**, **Exclude Layers**, **Layer Override Priority** (PCS0533) | Put the object on a layer that meets what it should |

## A collider turned off

**`collider.enabled`**, read and set, of any collider: your object's own (`GetComponent<Collider>()`,
`GetComponent<BoxCollider>()` and the other kinds), another object's, one a field or a list names, one a query or a touch
gave. Off, nothing meets it and no query finds it; on again, it meets what its object's layer meets. It changes in the
step of the tick that sets it. **`isTrigger`**, read and set, makes it a trigger or solid again from that tick's step:
what rests on it falls through, and `[On<Events.Touched>] OnTriggerEnter` and `[On<Events.Parted>] OnTriggerExit` hear
what comes in and goes out. Each is set in a statement of its own.

```csharp unity
public class Trapdoor : SimulatedIdentity
{
    public bool opened, gone;
    Collider door;
    void Awake() { door = GetComponent<Collider>(); } // kept: every use of `door` is your object's own collider

    [Simulate]
    void Drop()
    {
        if (opened)
            door.isTrigger = true; // what stands on the trapdoor falls through
        if (gone)
            door.enabled = false;
    }
}
```

Another object's colliders are changed the same way, one at a time where it has several:

```csharp unity
using System.Collections.Generic;

public class Vault : SimulatedIdentity
{
    public Collider bars;           // the Inspector's: this collider of the door's, and no other on it
    public List<Collider> lasers;
    public bool unlocked;

    [Simulate]
    void Watch()
    {
        if (!unlocked)
            return;
        if (bars != null)
            bars.enabled = false;
        foreach (var laser in lasers)
            laser.isTrigger = true;
        if (Physics.Raycast(transform.position, transform.forward, out RaycastHit hit, 2f))
            hit.collider.enabled = false; // whatever the ray meets
    }
}
```

A field names the collider you drop on it, or the object's first of that kind if you drop the object. One nothing set, or
whose object was destroyed, is `null`: test it first, or the Console says which line changed nothing.

Off is kept apart from the layer: a layer set while it's off leaves it off, and on again it's on the new layer. A
collider off in the Inspector that your code could turn on is in the simulation, off.

**Each collider has a switch of its own**: on an object with a `BoxCollider` and a `SphereCollider`, or two boxes,
turning one off leaves the others. For that the simulation keeps each collider after an object's first apart, which costs
a little at every tick (0.14 microseconds each on our machine, at rest): on the objects of a class that changes its own
colliders, or on every object if your code changes other objects'. An object with one collider costs nothing more.

**A collider that is off, or a trigger, weighs nothing**, as in Unity: the body's center of mass and how it turns are
its solid colliders', from the tick your code switches one. Its mass is yours either way. A non-convex `MeshCollider`
is never made a trigger, as in Unity.

**Refused, PCS0533:** a set inside another expression, or `&=`: set it whole,
`GetComponent<Collider>().enabled = false;`.

## A collider's size

Your code resizes a collider as in Unity: a `BoxCollider`'s `size` and `center`, a `SphereCollider`'s `radius` and
`center`, a `CapsuleCollider`'s `height`, `radius`, `center` and `direction`. Read or set them, `+=` and `*=` too, on your
object's own collider or another's. What it touches follows from the next step.

```csharp unity
public class Croucher : SimulatedIdentity
{
    public bool crouched;
    CapsuleCollider body;
    void Awake() { body = GetComponent<CapsuleCollider>(); } // kept: every use of `body` is your object's own collider

    [Command, WithOwnership]
    public void Crouch(bool down)
    {
        if (down == crouched)
            return;
        crouched = down;
        body.height = down ? 1f : 2f;
        body.center += new Vector3(0, down ? -0.5f : 0.5f, 0); // the feet stay where they are
    }
}
```

The object's scale sizes it as in Unity. Unity's own collider follows it with the runner's **Physics Mirror** on
([What Unity sees](#what-unity-sees-of-the-simulations-objects)). The body
keeps its mass; its center of mass and how it turns follow its colliders' new size. A size that is not a number changes
nothing. A body that grows into another is pushed out of it, so ask what's above before standing up (`Physics.CheckSphere`).

Resize your object's own collider where you can, as here. Code that resizes one a field, a list or a query names could
resize any, so every collider of the game is then kept ready for it, which costs a little at every tick.

Two things differ from Unity. A `Rigidbody` asleep on a floor stays sunk in it when its collider grows, until something
wakes it; the simulation's is pushed out in the next step. And on an object scaled unevenly, Unity sizes a capsule anew
only as its `height` or `radius` is set, not its `direction`; the simulation does for each.

**Refused:** another member of a collider, as a `MeshCollider`'s `sharedMesh` (PCS0510), and a set inside another expression
(PCS0533): give it a statement of its own.
:::

:::godot godot-csharp
A body is on its **Collision Layer** and meets by its **Collision Mask**, as in Godot: a rigid
body meets what its own mask has, a character's moves meet what the character's has, and an area finds what the area's
has. Two rigid bodies meet where either one's mask has the other's layer. A static or animatable body's mask stops
nobody: give the falling body the floor's layer. A body's own code reads and sets its layers:
`collision_layer` and `collision_mask` (`=` or `|=` a number written there), `set_collision_layer_value(n, on)` and
`set_collision_mask_value(n, on)` with `n` and `on` written there, and `get_collision_layer_value(n)` (in C#
`CollisionLayer`, `CollisionMask`, `SetCollisionLayerValue` and the others). The change is in the next step. Another
way of setting them is refused (PGD0090).

An area's `monitoring` (in C# `Monitoring`) turns its hearing off and on: `trap.monitoring = false`, or
`set_deferred("monitoring", false)`. A body in it leaves it as it goes off, and comes into it as it goes on.
:::

:::godot-csharp
In both 2D and 3D, check a single bit with `GetCollisionLayerValue(3)` or `GetCollisionMaskValue(3)`.
For reliable one-sided contacts after a layer change, make the change in a method on the concrete
body. Other nodes can call that method.
:::

:::godot godot-csharp
## A collider turned off

A `CollisionShape3D`'s, `CollisionShape2D`'s or `CollisionPolygon2D`'s **Disabled**, read and set in simulated code: a
shape of the script's own body by its path, or any body's by a field you drop the node on. Off, nothing meets it and no
query finds it; on again, it meets what its body's layer meets. It changes in the step of the tick that sets it.

```gdscript godot file=hero.gd
class_name Hero
extends SimulatedCharacterBody3D

@export var door: CollisionShape3D   # another body's, dropped here in the Inspector
@onready var standing: CollisionShape3D = $Standing
var crouched := false
var keys := 0


#@command @with_ownership
func crouch(down: bool) -> void:
	crouched = down
	standing.disabled = down
	$Crouched.disabled = not down   # start this one with Disabled on in the scene


#@simulate
func _step(_delta: float) -> void:
	if door and keys > 0:
		door.disabled = true        # everyone walks through
	move_and_slide()
```

```csharp godot-csharp file=Hero.cs
public partial class Hero : SimulatedCharacterBody3D
{
    [Export] public CollisionShape3D Door;       // another body's, dropped here in the Inspector
    [Export] public CollisionShape3D Standing;
    public bool Crouched;
    public int Keys;

    [Command, WithOwnership]
    public void Crouch(bool down)
    {
        Crouched = down;
        Standing.Disabled = down;
        GetNode<CollisionShape3D>("Crouched").Disabled = !down;   // start this one with Disabled on in the scene
    }

    [Simulate]
    void Step()
    {
        if (Door != null && Keys > 0)
            Door.Disabled = true;                // everyone walks through
        MoveAndSlide();
    }
}
```

`set_deferred("disabled", true)` (in C# `SetDeferred`) does the same, at once: the match has no physics callback to wait
for. A path is written in the call, and the build says which shapes the scene has when it finds none there (PGD0121).

**A character moves by the first of its shapes that is on**, in the scene's order, and through everything while none is.
Each shape has a switch of its own; a concave polygon goes off whole. The node shows the match's `disabled` on every
machine.

A shape that's off weighs nothing while another of the body's is on: the body's center of mass and how it turns are its
other shapes'. Its **Mass** stays the body's.

A shape your code names is a part of its body, kept apart, which costs a little at every tick. One no code names costs
nothing more.

## A collider's size

Your code resizes a shape as in Godot, and moves it on its body: the `size` of a box or a rectangle; the `radius` of a
sphere, a circle, a capsule or a cylinder; the `height` of those last two; a segment's `a` and `b`; and the node's own
`position`. Read or set them, one axis alone too. What it touches follows from the next step.

```gdscript godot file=croucher.gd
class_name Croucher
extends SimulatedCharacterBody3D

@onready var body: CollisionShape3D = $Body   # a CapsuleShape3D, 2 m tall
var crouched := false


#@command @with_ownership
func crouch(down: bool) -> void:
	if down == crouched:
		return
	crouched = down
	body.shape.height = 1.0 if down else 2.0
	body.position.y += -0.5 if down else 0.5   # the feet stay where they are


#@simulate
func _step(_delta: float) -> void:
	move_and_slide()
```

```csharp godot-csharp file=Croucher.cs
public partial class Croucher : SimulatedCharacterBody3D
{
    [Export] public CollisionShape3D Body;       // a CapsuleShape3D, 2 m tall
    public bool Crouched;

    [Command, WithOwnership]
    public void Crouch(bool down)
    {
        if (down == Crouched)
            return;
        Crouched = down;
        ((CapsuleShape3D)Body.Shape).Height = down ? 1f : 2f;
        Body.Position += new Vector3(0, down ? -0.5f : 0.5f, 0);   // the feet stay where they are
    }

    [Simulate]
    void Step()
    {
        MoveAndSlide();
    }
}
```

**A shape resource is shared, as in Godot**: resizing it resizes every node that has the same one, so each copy of a
scene crouches together. Tick **Resource > Local to Scene** on the shape, and each copy has its own.

**Refused (PGD0121, in C# PGC0012):** anything else of a shape set by simulated code, as a polygon's points or another
resource in `shape`. Give the body two shapes and swap which one is on.
:::

:::web
A body's `layer` is its bits (`1`, unless you say), and its `mask` the layers it meets (`-1`, the default, meets every
layer); two bodies meet where each one's mask has the other's layer. A query's `mask` says which layers it meets.
Simulated code reads and sets them as the match runs (`body.layer = 2`), for every collider of the body.

## A collider turned off

**`collider.enabled`**, read and set in simulated code, of any collider: the entity's own, asked for by its type or its
name, and another entity's. Off, nothing meets it and no query finds it; on again, it meets what its body's layer meets.
It changes in the step of the tick that sets it. Each collider has a switch of its own.

```ts web
import { defineEntity, Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Vault extends Simulated {
    locked = true;

    @simulate watch(door: Physics3D.BoxCollider, laser: Physics3D.CapsuleCollider) {
        door.enabled = this.locked;
        laser.enabled = this.locked;
    }
}

export const BankVault = defineEntity({
    vault: Vault,
    body: new Physics3D.Body({ type: "static" }),
    door: new Physics3D.BoxCollider({ size: new Vec3(2, 3, 0.2) }),
    laser: new Physics3D.CapsuleCollider({ radius: 0.05, height: 4 }),
    grate: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 0.1), offset: new Vec3(3, 0, 0), enabled: false }), // starts off
});

export class Alarm extends Simulated {
    @simulate static openAll() {
        for (const vault of BankVault.findAll()) vault.grate.enabled = true; // another entity's
    }
}
```

A collider that is off, or a trigger, weighs nothing while another of the body's is on: the body's center of mass, how
it turns, and its mass where you gave none are those of its solid colliders. A `CharacterController` has its own
`enabled`.

## A collider's size

Simulated code reads and sets a collider's `size`, `radius`, `height`, `offset` and `rotation`, and a hull's or a mesh's
`scale`, of the entity's own or another's. What it touches follows from the next step.

```ts web
import { command, defineEntity, Physics3D, Simulated, Vec3, withOwnership } from "@purrnet/cheetah";

export class Croucher extends Simulated {
    crouched = false;

    @command @withOwnership
    crouch(down: boolean, body: Physics3D.CapsuleCollider) {
        if (down === this.crouched) return;
        this.crouched = down;
        body.height = down ? 1 : 2;
        body.offset = body.offset.add(new Vec3(0, down ? -0.5 : 0.5, 0)); // the feet stay where they are
    }
}

export const Sneak = defineEntity({
    croucher: Croucher,
    physics: new Physics3D.Body({ lockRotationX: true, lockRotationZ: true }),
    body: new Physics3D.CapsuleCollider({ radius: 0.4, height: 2 }),
});
```

A `Vec3` is set whole: `box.size = new Vec3(1, 2, 1)`, not `box.size.y = 2`. A body with no `mass` of its own weighs what its
colliders do at their new size.
:::

:::unreal
A layer is Unreal's **Object Type**, and what it meets is its **Collision Responses**: two bodies stop each other where
each blocks the other's type. Collision Presets work as they are. The project's own object and trace channels too, the
first 16 of them.

`Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore)`, `SetCollisionResponseToAllChannels` and
`SetCollisionObjectType` change it as the match runs, for every collision component of the Actor. The responses are
`ECR_Block`, `ECR_Overlap` and `ECR_Ignore`. A component set to **Query Only** never stops a body, whatever it answers.

## A collider turned off

**`SetCollisionEnabled`**, of any collision component your class has in a `UPROPERTY`: a box, a sphere, a capsule or a
mesh. `NoCollision` and nothing meets it and no trace finds it; `QueryAndPhysics` and it's back. `QueryOnly` stops
nothing and is still found and overlapped; `PhysicsOnly` stops bodies and is found by nothing. It changes in the step of
the tick that sets it, and each component has a switch of its own.

```cpp unreal
#include "Components/BoxComponent.h"

UCLASS()
class AVault : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Door;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Grate;
	UPROPERTY() bool bLocked = true;

	SIMULATE() void Watch()
	{
		Door->SetCollisionEnabled(bLocked ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
};

UCLASS()
class AAlarm : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AVault> Vault;
	UPROPERTY() bool bRings = false;

	SIMULATE() void Listen()
	{
		if (bRings && Vault && !Vault->Grate->IsCollisionEnabled())
			Vault->Grate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);   // another Actor's
	}
};
```

**`SetGenerateOverlapEvents`** turns one component's overlap events off and on. Turn them off while something is inside
and `ON(Parted)` comes; turn them back on and `ON(Touched)` does, even if neither of the two moves (Unreal waits until one
does). `GetGenerateOverlapEvents` reads it.

In a Blueprint: drag the component into **Simulated Tick**'s graph and use its **Set Collision Enabled**, **Get Collision
Enabled**, **Is Collision Enabled**, **Is Query Collision Enabled**, **Is Physics Collision Enabled**, **Set Generate Overlap
Events** and **Get Generate Overlap Events** nodes.

The Actor's components show the match's setting on every machine. A component that is off, or Query Only, weighs nothing
while another of the Actor's is solid: its center of mass and how it turns are those of the solid ones. Set the Purr
Body's **Mass** if the Actor should keep its mass. For the whole Actor at once, write `SetActorEnableCollision(false)`.

A component your code names is kept apart, which costs a little at every tick. One no code names costs nothing more. What
a component meets stays the Actor's: `Body->SetCollisionResponseToChannel`.

## A collider's size

Your code resizes a collision component as in Unreal, `SetBoxExtent`, `SetSphereRadius`, `SetCapsuleSize`,
`SetCapsuleRadius` and `SetCapsuleHalfHeight`, and [moves it](#a-part-that-moves) on its Actor. The getters read them back,
scaled and unscaled. What it touches follows from the next step.

```cpp unreal
#include "Components/CapsuleComponent.h"

UCLASS()
class ACroucher : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Pill;   // attached to the Actor's root
	UPROPERTY() bool bCrouched = false;

	COMMAND(WithOwnership) void Crouch(bool bDown)
	{
		if (bDown == bCrouched) return;
		bCrouched = bDown;
		Pill->SetCapsuleHalfHeight(bDown ? 45.f : 90.f);
		Pill->AddRelativeLocation(FVector(0, 0, bDown ? -45 : 45));   // the feet stay where they are
	}
};
```

In a Blueprint: drag the component into **Simulated Tick**'s graph and use its **Set Box Extent**, **Set Sphere Radius**,
**Set Capsule Size**, **Set Relative Location** and the others.

The Actor's scale sizes it as in Unreal, and the components show the match's size on every machine. A character that walks by its capsule crouches with
`Match::SetCapsuleHalfHeight` ([A character](#a-character)). Set the Purr Body's **Mass** if a resized Actor should keep its
weight.

## A part that moves

A door's panel on a hinge, a turret's barrel, a muzzle: name the component in a `UPROPERTY` and simulated code asks where
it is and moves it, by Unreal's own calls. Any component with a place will do: a Scene Component, an Arrow, a Camera, a
light, a mesh, a collision component. What is attached to one goes with it, and so does its collision.

```cpp unreal
#include "Components/StaticMeshComponent.h"

UCLASS()
class AHingedDoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;         // at the door's edge
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Panel;    // attached to Hinge: it blocks where it is
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Handle;        // attached to Panel
	UPROPERTY() bool bOpen = false;
	UPROPERTY() float Angle = 0;

	AHingedDoor()
	{
		Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
		Hinge->SetupAttachment(RootComponent);
		Panel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Panel"));
		Panel->SetupAttachment(Hinge);
		Panel->SetRelativeLocation(FVector(50, 0, 0));
		Handle = CreateDefaultSubobject<USceneComponent>(TEXT("Handle"));
		Handle->SetupAttachment(Panel);
	}

	SIMULATE() void Swing()
	{
		Angle = FMath::FInterpConstantTo(Angle, bOpen ? 90.f : 0.f, Match::DeltaTime(), 180.f);
		Hinge->SetRelativeRotation(FRotator(0, Angle, 0));
	}

	bool IsInReach(const FVector& From) const { return FVector::Dist(From, Handle->GetComponentLocation()) < 150; }
};
```

- **Asked**: `GetComponentLocation`, `GetComponentRotation`, `GetComponentQuat`, `GetComponentScale`,
  `GetComponentTransform`, `GetForwardVector`, `GetRightVector`, `GetUpVector`, and `GetRelativeLocation`,
  `GetRelativeRotation`, `GetRelativeScale3D`, `GetRelativeTransform`.
- **Said**: `SetRelativeLocation`, `SetRelativeRotation`, `SetRelativeLocationAndRotation`, `SetRelativeScale3D`,
  `SetRelativeTransform`, the same of `World`, and `AddRelativeLocation`, `AddRelativeRotation`, `AddLocalOffset`,
  `AddLocalRotation`, `AddWorldOffset` and `AddWorldRotation`. None of them sweeps: trace first where something may be in
  the way.

In a Blueprint: drag the component into **Simulated Tick**'s graph and use the same nodes, **Get World Location**, **Set
Relative Rotation**, **Get Forward Vector** and the others.

Every machine shows the parts moving smoothly between ticks. A component no simulated code names is this machine's alone.

| What | Do this |
| --- | --- |
| The Actor's root | It's the Actor: move it with `SetActorLocation` and `SetActorRotation` |
| A component on a bone, or at the end of a Spring Arm | The match has it where it rests. Ask a Purr Animator for a bone: `Animator->GetSocketLocation(TEXT("hand_r"))` |
| A camera with **Use Pawn Control Rotation** | Read which way the player looks with `Input::GetControlRotation()` |
| A Skeletal Mesh that a Purr Animator plays or with collision on its bones, a Purr Wheel, a Physics Constraint, or what carries one | Its place can be asked and not moved |
| `AttachToComponent`, `DetachFromComponent` | A component stays on the one it's made on. Attach an Actor with `AttachToActor` |
| An Actor of the level attached to a part that moves | It goes with the Actor's root. Make it a component, or move it in simulated code |
:::

## Touches

The match reports when two colliders start and stop touching. A trigger's touch is marked as a trigger's. A touch is heard in simulated
code, which may change the match; a {{local-handler}} hears it on this machine, for a sound or a spark.

```csharp unity
public class Wallet : SimulatedIdentity
{
    public int coins, health = 100;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.CompareTag("Coin"))
            coins += 1;
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        if (collision.relativeVelocity.magnitude > 8)
            health -= 10;
    }
}
```

```gdscript godot file=coin.gd
class_name Coin
extends SimulatedArea3D

var taken := false


#@on(body_entered)
func _entered(body: Node3D) -> void:
	if body is Crate and not taken:
		(body as Crate).apply_central_impulse(Vector3.UP * 5.0 * (body as Crate).mass)
		taken = true
		queue_free()
```

```csharp godot-csharp file=Coin.cs
public partial class Coin : SimulatedArea3D
{
    public bool Taken;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (Taken) return;
        if (t.Other is Crate crate)
            crate.ApplyCentralImpulse(Vector3.Up * 5f);
        Taken = true;
        QueueFree();
    }
}
```

```ts web
import { on, Physics3D, Simulated, type i32 } from "@purrnet/cheetah";

export class Purse extends Simulated {
    coins: i32 = 0;
    health: i32 = 100;

    @on(Physics3D.Touched) touched(e: Physics3D.Touched) {
        if (e.trigger) this.coins += 1;           // it came into a trigger
    }

    @on(Physics3D.Hit) hit(e: Physics3D.Hit) {
        if (e.speed > 8) this.health -= 10;       // met something fast
    }
}
```

```cpp unreal
UCLASS()
class ACoin : public ASimulatedActor
{
	GENERATED_BODY()
};

UCLASS()
class AWallet : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Coins = 0;
	UPROPERTY() int32 Health = 100;

	ON(Touched) void Collect(const FTouched& Touch)
	{
		if (Cast<ACoin>(Touch.Other))
			Coins += 1;
	}

	ON(Hit) void Bump(const FHit& Hit)
	{
		if (Hit.Speed > 800)
			Health -= 10;
	}
};
```

:::unity
## Collision and trigger messages

Mark `OnCollisionEnter`, `OnCollisionStay`, `OnTriggerEnter` and `OnTriggerStay` with `[On<Events.Touched>]`, and
`OnCollisionExit` and `OnTriggerExit` with `[On<Events.Parted>]`, and the simulation sends them, on every machine, as
its physics finds two colliders touching, staying in touch, or no longer touching (above).
`OnCollisionEnter2D` and the other 2D messages are sent to 2D bodies the same way: [the 2D page](physics2d.md).

Unity's own physics doesn't move a simulated object, and sends a touch only of what it moves itself: an unmarked one
never runs for the match's touches. The build warns of it (PCS0909), and the quick fix adds the mark. What only shows
the touch (a sound, a spark) is marked `[On<Events.Touched>, Local]` (or `[On<Events.Parted>, Local]`): it runs on
this machine as its simulation sees the touch, changes nothing of the match, and reads its own object alone (what the
touch was, how hard and against what, is kept in a field by the simulated handler).

As in Unity, a collision message goes to both bodies' objects and a trigger message to the trigger's and to the
object of what came in; each is sent once for each pair of colliders, so a body of two colliders on the floor hears
`OnCollisionEnter` twice.

A script on a child of a `PurrRigidbody`'s object that has a trigger of the body's (a sword's hitbox, a ground sensor)
hears that trigger's messages, as in Unity: `OnTriggerEnter` goes to the trigger's object, to the object of what came
in (its `PurrRigidbody`'s object where it has one), and to the trigger's `PurrRigidbody`'s object. A solid collider's
object hears nothing: PhysX sends a solid collider's collisions, and its touch of another object's trigger, to its
body's object alone, and so does the simulation. An `OnCollisionEnter` on a child's object, or an `OnTriggerEnter` on
a solid one's, never runs, in Unity or here, and the build warns of it. Hear it on the `PurrRigidbody`'s object, where
`collision.GetContact(0).thisCollider` is the collider that touched, or make the child's collider a trigger. The
`PurrRigidbody`'s object hears a touch before the child's object does ([Where it behaves differently from
Unity](#where-it-behaves-differently-from-unity)).

**Taken:** a trigger message's `Collider` is the object of the collider that came in, as a query's is
(`other.GetComponent<Wallet>()`, `other.CompareTag("Player")`, `other.transform.position`). A `Collision`'s
`gameObject` and `transform` (the other body's object), `collider` (the other's collider's object), `thisCollider`,
`relativeVelocity`, `contacts`, `contactCount`, `GetContact(i)`, `impulse`, and `foreach (ContactPoint contact in
collision)` (Unity 6000.0's); a `ContactPoint`'s `point`, `normal`, `separation`, `impulse`, `thisCollider` and
`otherCollider`. A `Collision` can be handed to a method of your own, as any value.

**Refused, each with what to write:**

| You wrote | Write instead |
|---|---|
| `OnCollisionStay` or `OnTriggerStay` marked `, Local` (PCS0519) | Keep the state in a field from the simulated Stay handler and show it in a `[View]` method |
| A message handed something other than Unity's (PCS0519) | `OnCollisionEnter(Collision collision)`, `OnTriggerEnter(Collider other)` |
| `collision.rigidbody`, `collision.body` (PCS0533) | `collision.gameObject.GetComponent<PurrRigidbody>()`: Unity's own `Rigidbody` is no body of the match |
| `collision.thisRigidbody` and its velocities (PCS0533) | `GetComponent<PurrRigidbody>()` |
| `collision.GetContacts(array)` (PCS0533) | `collision.contacts`, or `collision.GetContact(i)` up to `collision.contactCount` |
| `new Collision()` (PCS0533) | Nothing: a message is handed the touch its physics found |
| `relativeVelocity`, `impulse`, the contacts, or another object's components, tag or place in an `[On<Events.Touched>, Local]` method (PCS0533) | Read them in the simulated handler and keep what is shown in a field, which a `[View]` method shows: a local handler runs at this machine's frame, when the physics and the match have gone on, and is handed its own object alone |

### The touch as the simulation's event

The same touches are events of the simulation's own, which a method of any name hears, in Unity's words:
`Events.Touched` as two colliders start touching, `Events.Parted` as they stop, and `Events.Hit` as two bodies meet
fast.

```csharp unity
public class Knight : SimulatedIdentity
{
    public int health = 100;
    public GameObject theirs;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.trigger) return;                         // a trigger's touch and a solid one are one event
        if (t.other.CompareTag("Player")) { }          // t.other: the GameObject touched
        if (t.relativeVelocity.magnitude > 8)
            health -= 10;
    }

    [On<Events.Parted>] void OnParted(Events.Parted p) { }                   // p.other, p.collider, p.thisCollider, p.trigger
    [On<Events.Hit>] void OnHit(Events.Hit h) { if (h.speed > 8) health -= 10; } // h.other, h.point, h.normal, h.speed
}
```

`t.collider` is the other's collider, as a `Collision`'s is, and `t.thisCollider` yours. What was touched is a
`GameObject`, as a `public GameObject target` field is (`t.other == target`): everything that can be touched came from
a scene's object or a prefab. `t.contacts` are the `ContactPoint`s of the pair, as a `Collision`'s are.

An `[On<Events.Touched>, Local]` method is plain C#, which Unity's runner calls on this machine as it hears the touch,
with Unity's own objects:

```csharp unity
public class Bell : SimulatedIdentity
{
    public AudioSource clang;

    [On<Events.Touched>, Local]
    void OnTouchedLocal(Events.Touched t)
    {
        if (t.other != null && t.other.CompareTag("Metal"))
            clang.Play();
    }
}
```

- `t.other` is null where this machine shows nothing for it.
- `t.collider` and `t.thisCollider` are Unity's own `Collider`s: the first of its kind on the object, or a second one of
  a kind (a second `BoxCollider`) where the touch was on it. Each is null where the object has more than one it could
  be.
- It runs once, as this machine predicts the tick, and isn't taken back if the server's run doesn't find the touch.
  `OnTouchedLocal([Verified] Events.Touched t)` runs only once the server has confirmed it.
- `relativeVelocity` and `contacts` are refused there (PCS0533), as is a broken joint's `j.joint`. Read them in the
  simulated handler and keep what is shown in a field.
:::

:::godot
A `SimulatedRigidBody3D` or `SimulatedArea3D` hears touches by its signals: a function with `#@on(body_entered)` above it runs as
another body starts touching it (or comes into the area), and one with `#@on(body_exited)` as it stops. Each runs once for
each other body, however many collision shapes the two have, as in Godot: as the first two of them meet, and as the last
two let go. Add `@local` for what only shows the touch ([Views and local code](views.md)). An `Area3D` meets a body
where its own mask has the body's layer, while its **Monitoring** is on. No area hears another, so **Monitorable** does
nothing. An `Area3D` with no script is in the match only where a simulated field is set to it (nothing else would hear
it).

A `SimulatedCharacterBody3D` is kinematic. When it walks into a `StaticBody3D`, neither body
is dynamic, so the pair produces no solid contact event. Check `is_on_wall()` after
`move_and_slide()` and use `get_slide_collision(i).get_collider()` to identify the wall.
To detect a character at a doorway, extend a `SimulatedArea3D` in front of the wall and
listen for `body_entered` and `body_exited` on the area.

If a crate leaves a `SimulatedArea3D`, the simulated `body_exited(body)` handler can still match
`body is Crate`. If the crate calls `queue_free()` while inside, the area still hears the exit,
but `body == null` and the type check fails. To count all occupants, decrement the count before
checking the body's type.

For a ball striking an animatable gate, hear the signals on the rigid ball. The 3D crate example
uses the rigid body's `mass` to scale the impulse. In [2D](physics2d.md), the Inspector's **Mass**
affects physics but simulated GDScript can't read it. Give the ball a tuned impulse directly.

GDScript has no separate high-speed hit signal. For a skiff that takes damage ramming a fixed wall,
save its incoming velocity in simulated code before the physics step. In `body_entered`, check that
the other body is a wall and use the saved speed for damage. The solver may already have slowed
the skiff by then. For two moving bodies, use the length of the difference between their incoming
velocities for relative speed. This measures speed, not the collision impulse.
:::

:::godot-csharp
Use `[On<Events.Touched>]` and `[On<Events.Parted>]` for the start and end of a physics contact or
area overlap. Each comes once for each other node, however many collision shapes the two have, as Godot's `body_entered`
does. A solid contact requires at least one dynamic body. The other node, `t.Other`,
can be a floor baked from a `StaticBody3D` with no script. In simulation, test for a simulated script
such as `t.Other is Crate`. Use `t.Trigger` to distinguish an area contact from a solid one. A solid
contact alone doesn't tell you whether the other body is static.

`[On<Events.Hit>]` is for two bodies that meet faster than 1 m/s, such as a skiff that takes damage ramming a wall:

```csharp godot-csharp file=Skiff.cs
using Godot;
using PurrNet.Cheetah;

public partial class Skiff : SimulatedRigidBody3D
{
    [Export] public AudioStreamPlayer3D Crash;
    public float Health = 100;

    [On<Events.Hit>]
    void OnHit(Events.Hit h)
    {
        if (h.Speed > 8) Health -= h.Speed; // h.Other, h.Point, h.Normal (the way this body was pushed)
    }

    [On<Events.Hit>, Local]
    void OnHitLocal(Events.Hit h) => Crash.Play(); // on this machine, as it hears it
}
```

Both bodies hear a hit, on every tick they go on meeting that fast: one for the two bodies, where their shapes met fastest.

A `SimulatedCharacterBody3D` is kinematic. When it walks into a `StaticBody3D`, `MoveAndSlide()`
can stop it just short of the wall. Even if their shapes touch, this pair sends no solid contact
events. After each move, compare `IsOnWall()` with the previous result to detect when the character
starts or stops pushing against a wall. To see which colliders it met, loop over
`GetSlideCollisionCount()` and read `GetSlideCollision(i).GetCollider()`.

For an entrance that detects a character even when it stands still, extend a `SimulatedArea3D`
in front of the wall so the character overlaps it. The character can hear both events with
`Trigger` set, even though neither object is dynamic.

To check the Godot type with `t.Other is StaticBody3D`, use a [local handler](views.md) such as
`[On<Events.Touched>, Local]`. The same type test in simulation gives PCS0130.

In `[On<Events.Parted>, Local]` and `[On<Events.Parted>, Local, Verified]`, check `p.Other` for
`null` before using it. For example, if a projectile calls `QueueFree()` while inside an area,
the area can still hear `Parted` after the projectile is gone.

An `Area3D` meets a body where its own mask has the body's layer, while its
**Monitoring** is on. No area hears another, so **Monitorable** does nothing. An
`Area3D` with no script is in the match only where a simulated field is set to it
(nothing else would hear it).
:::

:::web
`@on(Physics3D.Touched)` and `@on(Physics3D.Parted)` give `other` (the entity touched, or `null`), `part` and
`otherPart` (the colliders, where a body has several), and `trigger`. `@on(Physics3D.Hit)` gives
`other`, `point`, `normal` and `speed`, for a meeting faster than `Physics3D.hitSpeed` (1 m/s by default). A `static`
handler with a part as a parameter (`static hit(e: Physics3D.Touched, crate: CrateState)`) hears the touches of every
entity that has it.
:::

:::unreal
`ON(Touched)` and `ON(Parted)` give the `Other` (null for scenery, or for an Actor that is gone) and `bSensor`, true
where one of the two is a trigger. Each comes once for each other Actor, however many components of the two touch: as
the first two do, and as the last two let go. What one component blocks and another overlaps is told as two. `ON(Hit)`
gives `Other`, `ImpactPoint`, `ImpactNormal` (the way this Actor was pushed) and `Speed` in centimeters a second, for
two that meet faster than 1 m a second, where they met fastest. `ON(Touched, Local) UFUNCTION()` hears it on this
machine alone, for a sound or a spark.

A component that blocks some kinds of object and overlaps others does both. Two triggers don't sense each other: one of
the two has to block something.

A trigger and what comes into it both need **Generate Overlap Events** on, as in Unreal. A Skeletal Mesh has it off until you
turn it on, and so has a Static Mesh Actor. What two components block is told either way.

In a Blueprint: **On Touched (Simulated)**, **On Parted (Simulated)** and **On Hit (Simulated)**. Unreal's own Begin
Overlap and Event Hit are this machine's.
:::

## A character

A character is a capsule your code walks: it climbs ground up to a slope limit and steps up to a step height, slides
along what it meets, and says whether it stands on the ground. It can block a dynamic body.

```csharp unity
public class Walker : SimulatedIdentity
{
    public float speed = 6, jump = 5, gravity = -20;
    CharacterController controller;
    float fall;
    [On<Events.EarlySpawned>] void OnEarlySpawned() { controller = GetComponent<CharacterController>(); }
    [Simulate]
    void OnTick()
    {
        if (controller.isGrounded && fall < 0) fall = -2;
        var move = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
        controller.Move(move * speed * Match.deltaTime);
        if (Input.GetButtonDown("Jump") && controller.isGrounded) fall = jump;
        fall += gravity * Match.deltaTime;
        controller.Move(Vector3.up * fall * Match.deltaTime);
    }
}
```

```gdscript godot file=hero.gd
class_name Hero
extends SimulatedCharacterBody3D

var speed := 5.0
var jump_speed := 6.0


#@simulate
func _step(delta: float) -> void:
	velocity.x = Input.get_axis("ui_left", "ui_right") * speed
	if is_on_floor():
		if Input.is_action_just_pressed("ui_accept"):
			velocity.y = jump_speed
	else:
		velocity += get_gravity() * delta
	move_and_slide()
```

```csharp godot-csharp file=Hero.cs
public partial class Hero : SimulatedCharacterBody3D
{
    public float Speed = 5f;
    public float JumpSpeed = 6f;
    public bool WantsToJump;

    [Simulate]
    void Step()
    {
        var vel = Velocity;
        vel.X = Speed;
        if (IsOnFloor())
        {
            if (WantsToJump) vel.Y = JumpSpeed;
        }
        else
        {
            vel += GetGravity() * Match.DeltaTime;
        }
        Velocity = vel;
        MoveAndSlide();
    }
}
```

```ts web
import { defineEntity, Match, Physics3D, simulate, Simulated, Vec3, type f32 } from "@purrnet/cheetah";

export class HeroState extends Simulated {
    speed: f32 = 5;
    fall: f32 = 0;
    grounded = false;

    @simulate step(controller: Physics3D.CharacterController) {
        const dt = Match.deltaTime;
        if (controller.isGrounded && this.fall < 0) this.fall = -2;
        this.fall += -20 * dt;
        controller.move(new Vec3(this.speed * dt, this.fall * dt, 0));
        this.grounded = controller.isGrounded;
    }
}

export const Hero = defineEntity({
    state: HeroState,
    controller: new Physics3D.CharacterController({ radius: 0.4, height: 1.8, slopeLimit: 45, stepOffset: 0.35 }),
});
```

```cpp unreal
UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(EditDefaultsOnly) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditDefaultsOnly) TObjectPtr<UInputAction> JumpAction;

	AWalker()
	{
		UCapsuleComponent* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Capsule->SetCollisionProfileName(TEXT("Pawn"));
		RootComponent = Capsule;
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
	}

	SIMULATE(WithOwner) void Walk()
	{
		const FVector2D Way = Input::Axis2D(MoveAction);
		Movement->AddMovementInput(FVector(Way.Y, Way.X, 0));
		if (Input::Triggered(JumpAction)) Movement->Jump();
	}
};
```

:::unity
A `CharacterController` on your object is the simulation's, with the Inspector's Height, Radius, Center, Slope Limit,
Step Offset, Skin Width and Min Move Distance, and your code moves it as Unity's tutorials do (above). The package's
`PurrCharacterController` is the same, with a **Rewind** toggle (Hitting what a player saw, below), and it is the one
to use where plain C# (a HUD, a landing sound, a `[View]`) reads `isGrounded`, `velocity` or `collisionFlags`: Unity's own
is off while the match moves the object, and tells plain C# it never touches the ground.

`Move` moves it at the call: the next line reads the new `transform.position` and `isGrounded`. It climbs ground up to
Slope Limit and a step up to Step Offset, slides along what it meets, and stays Skin Width from what it touches,
closer only where it fits no other way, as in a narrow corridor or a low door.
`SimpleMove`, `velocity`, `collisionFlags` and the settings are read and set as in Unity. Off (`enabled = false`, or
unticked in the Inspector), a `Move` doesn't move it and everything passes through it; `detectCollisions = false` lets
bodies through while its own moves still meet them. A body that comes at it is stopped by it, and none pushes it. It
passes through triggers, which hear it come and go. A `PurrRigidbody` on the same object is left out, with a warning:
the controller moves the object. **Make Simulated** ports a script that moves one.

Another object's controller is moved, read and set the same way: a `public CharacterController rider;` field the
Inspector fills, `other.GetComponent<CharacterController>()`, or a search (`GetComponentInChildren<CharacterController>()`).
Test it for `null` first: where there is none, the line does nothing and logs an error once.

**Refused, PCS0533:** `enableOverlapRecovery` (always on), `new
CharacterController()` (put one on the object in the Inspector), and a Collider's other members through it
(`attachedRigidbody`, `bounds`, `ClosestPoint`).
:::

:::godot godot-csharp
Extend `SimulatedCharacterBody3D`, set `velocity` and call `move_and_slide()` (in C# `Velocity`, `MoveAndSlide()`), as
in Godot. Its one shape (a box, sphere or capsule) is cast along `velocity * delta`, stopped where it meets what its
mask has, and slid along what it met, up to **Max Slides** times; what it met is a floor, a wall or a ceiling by **Floor
Max Angle** against **Up Direction**. A floor doesn't slide it down (**Stop On Slope**), and while it stood on a floor
and isn't going up, it's put back down on it within **Floor Snap Length**. A slope steeper than that is a wall: it stops
at the foot of one, and slides down one it lands on. As in Godot, it stops at a rigid body and doesn't push it: your code
does ([below](#moving-platforms-and-pushing-crates)).

The call computes the slide and contacts immediately. The physics step applies the displacement later
in the tick. Reading `position` (`Position` in C#) just after the call still gives the starting point.
Assigning a respawn position then leaves the slide pending, so a falling character can end up below
the spawn point. For a stationary respawn, set the position and clear velocity before calling
`move_and_slide()` (`MoveAndSlide()` in C#).

- `is_on_floor()`, `is_on_wall()`, `is_on_ceiling()` and their `_only` forms, `get_floor_normal()`, `get_wall_normal()`
  read what its last move left.
- What it stands on takes it along (a body code moves or turns, or one with a speed), and it keeps that speed as it
  jumps or walks off, or not, by **Platform On Leave**; `get_platform_velocity()` is it.
- `get_gravity()` is the project's **Default Gravity**, whatever an area sets. A direction turned as the character is
  is `transform.basis * direction` (`Transform.Basis * direction` in C#).
- `get_slide_collision_count()`, `get_slide_collision(i)` and `get_last_slide_collision()` give what its move met, a
  `KinematicCollision3D` with `get_normal()`, `get_position()`, `get_collider()`, `get_travel()`, `get_remainder()` and
  `get_angle(0, up)`; `get_real_velocity()` and `get_last_motion()` too. Where it stopped against several things at once,
  `get_collision_count()` is how many, one contact for each shape it touches, and `get_collider(1)`, `get_normal(1)`,
  `get_position(1)` and `get_angle(1, up)` ask the second.
- `move_and_collide(motion)` moves it once along `motion` and gives what stopped it, or `null`. It keeps one contact, as in
  Godot: `move_and_collide(motion, false, 0.001, false, 4)` (`MoveAndCollide(motion, maxCollisions: 4)` in C#) keeps up to 4.
- `move_and_collide(motion, true)` and `test_move(from, motion)` try a move without making it ([What a body would
  meet](#what-a-body-would-meet)).
- In **Floating** motion mode all it meets is a wall: nothing is a floor or a ceiling, snaps it or takes it along, and
  it doesn't slide along what it meets more squarely than **Wall Min Slide Angle**.

**Constant Speed**, **Block On Wall**, **Slide On Ceiling**, **Wall Min Slide Angle** (but in Floating), **Platform Floor
Layers**, **Platform Wall Layers** and **Axis Lock** do nothing in the match. The build warns where one isn't Godot's default
(PGD0092). To keep a character in line, set that axis of its `velocity` to 0, and of its `position` back to the line, each
tick before `move_and_slide()`.

`move_and_slide()` and the others on another class, or a character whose shape isn't one box, sphere or capsule, are
refused (PGD0093; PGC0003 in C#).

### Moving platforms and pushing crates

A moving or turning 3D platform carries loose rigid bodies by friction. Set **Physics Material Override** on
the deck and the crate. With friction 1 on both, the crate accelerates with the deck. With friction 0 on either,
the deck can slide underneath it. For a loose crate, a scriptless `RigidBody3D` with a `CollisionShape3D` is enough.

To check determinism, compare the same crate at the same tick across peers or replays. Two crates on
identical decks can tip differently after a reversal. To compare scripted and scriptless decks, keep
the crate's position and scene order fixed between runs and change only the deck script.

Two bodies that touch mix their materials as in Godot. The lower **Friction** counts, or a **Rough** body's own, and the
higher of the two where both are Rough. Their **Bounce** adds up, to 1 at the most, and an **Absorbent** body's is taken
away. A body with no material has a friction of 1 and no bounce.

A platform is a `SimulatedAnimatableBody3D` (or `2D`) that its own tick moves. A character standing on it rides
along, and its `get_platform_velocity()` is the platform's speed:

```gdscript godot file=platform.gd
class_name Platform
extends SimulatedAnimatableBody3D

@export var speed := 2.0
@export var distance := 6.0
var travelled := 0.0
var direction := 1.0


#@simulate
func _move(delta: float) -> void:
	position += Vector3(direction * speed * delta, 0.0, 0.0)
	travelled += speed * delta
	if travelled >= distance:
		travelled = 0.0
		direction = -direction
```

```csharp godot-csharp file=Platform.cs
public partial class Platform : SimulatedAnimatableBody3D
{
    [Export] public float Speed = 2f;
    [Export] public float Distance = 6f;
    public float Travelled;
    public float Direction = 1f;

    [Simulate]
    void Move()
    {
        Position += new Vector3(Direction * Speed * Match.DeltaTime, 0f, 0f);
        Travelled += Speed * Match.DeltaTime;
        if (Travelled >= Distance)
        {
            Travelled = 0f;
            Direction = -Direction;
        }
    }
}
```

#### Conveyor belts

Set a `StaticBody3D`'s (or `2D`'s) **Constant Linear Velocity** in the Inspector, and it carries the bodies and characters on it
while it stays where it is. **Constant Angular Velocity** makes it a turntable. A tile's **Linear Velocity** in a TileSet
works the same way. Simulated code can change a body's, such as a lever that starts a belt:

```gdscript godot file=lever.gd
class_name Lever
extends SimulatedIdentity

@export var belt: StaticBody3D


func pull() -> void:
	var on := belt.constant_linear_velocity != Vector3.ZERO
	belt.constant_linear_velocity = Vector3.ZERO if on else Vector3(2.0, 0.0, 0.0)
```

```csharp godot-csharp file=Lever.cs
public partial class Lever : SimulatedIdentity
{
    [Export] public StaticBody3D Belt;

    public void Pull()
    {
        bool on = Belt.ConstantLinearVelocity != Vector3.Zero;
        Belt.ConstantLinearVelocity = on ? Vector3.Zero : new Vector3(2f, 0f, 0f);
    }
}
```

In 2D, a crate that sleeps on a belt stays put when the belt starts, as in Godot. Turn its **Can Sleep** off.

A crate is a rigid body with a collision shape (the `Crate` above; one with no script is in the match too).
As in Godot, a character stops at a crate it walks into and doesn't move it. To push it, give what it slid into an
impulse:

```gdscript godot file=pusher.gd
class_name Pusher
extends SimulatedCharacterBody3D

@export var speed := 5.0
@export var shove := 3.0


#@simulate
func _walk(delta: float) -> void:
	var input := Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")
	velocity.x = input.x * speed
	velocity.z = input.y * speed
	if not is_on_floor():
		velocity += get_gravity() * delta
	move_and_slide()
	for i in range(get_slide_collision_count()):
		var hit := get_slide_collision(i)
		if hit.get_collider() is Crate:
			(hit.get_collider() as Crate).apply_central_impulse(-hit.get_normal() * shove)
```

```csharp godot-csharp file=Pusher.cs
public partial class Pusher : SimulatedCharacterBody3D
{
    [Export] public float Speed = 5f;
    [Export] public float Shove = 3f;

    [Simulate]
    void Walk()
    {
        Vector2 input = Input.GetVector("ui_left", "ui_right", "ui_up", "ui_down");
        var vel = Velocity;
        vel.X = input.X * Speed;
        vel.Z = input.Y * Speed;
        if (!IsOnFloor()) vel += GetGravity() * Match.DeltaTime;
        Velocity = vel;
        MoveAndSlide();
        for (int i = 0; i < GetSlideCollisionCount(); i++)
        {
            var hit = GetSlideCollision(i);
            if (hit.GetCollider() is Crate crate)
                crate.ApplyCentralImpulse(-hit.GetNormal() * Shove);
        }
    }
}
```
:::

:::web
Put a `Physics3D.CharacterController` on the entity in place of a body; it is a kinematic capsule. Its `radius`,
`height`, `offset`, `slopeLimit` (degrees), `stepOffset`, `skinWidth`, `minMoveDistance`, `enabled` and
`detectCollisions` are set in `defineEntity` and read and set in simulated code. `controller.move(motion)` moves it by
`motion` meters at the call and returns its collision flags (1 sides, 2 above, 4 below); `simpleMove(speed)` moves it
at `speed` meters a second with gravity and returns whether it is on the ground. In the air it keeps the speed it was last
given on the ground. `isGrounded`, `velocity` and `collisionFlags` read what its last move left. Off (`enabled` false), a
move does nothing and nothing meets it; `detectCollisions` false lets bodies through while its own moves still meet them.
:::

:::unreal
`UPurrCharacterMovement` is Unreal's character movement for the match: the same names and settings (Max Walk Speed, Max
Acceleration, Ground Friction, Max Step Height, Walkable Floor Angle, Jump Z Velocity, Air Control, Crouched Half Height,
Orient Rotation To Movement and more), on any simulated Actor whose root is a Capsule Collision. It accelerates, jumps
(held up to Jump Max Hold Time), crouches with `Crouch` and `UnCrouch`, is thrown by `Launch`, and goes where the lift it
stands on goes. `Velocity`, `IsMovingOnGround()`, `IsFalling()` and `IsCrouching()` read it, and `ON(Landed)` hears how
fast it landed. With Use RVOAvoidance they [go around each other](navigation.md#going-around-each-other). In a Blueprint:
Add > Purr Character Movement, and its nodes.

`ACharacter` isn't simulated. Put its Skeletal Mesh and Animation Blueprint on the simulated Actor ([Animation](animator.md)).

For a movement of your own, derive from it and override `NextVelocity` or `Move`, or call what it walks by:
`Match::MoveCapsule(Motion, 45, 45)` takes the Actor's capsule as far along `Motion` as it can go, up steps of 45 cm and
slopes of 45 degrees, and says what it met (`bFloor`, `bCeiling`, `bSide`). Steeper ground is a side and no floor: it
slides down it, as `ACharacter` does.

It pushes the bodies it walks into and presses down on the one it stands on, as `ACharacter` does and by its settings
(**Physics Interaction** in its Details: Push Force Factor, Initial Push Force Factor, Push Force Scaled To Mass, Mass,
Standing Downward Force Scale). A crate of 40 kg goes ahead of it, one of 200 kg slows it down, and one too heavy for the
force stays where it is. Untick **Enable Physics Interaction**, and it pushes nothing.

For a side scroller, tick **Constrain to Plane**: it keeps to the plane it's placed in, whatever it's told, thrown by or
stands on, and a wall that stands askew stops it. **Plane Constraint Normal** is the way the plane faces: (0, 1, 0) is the
XZ plane, (1, 0, 0) the YZ plane. A movement of your own gives it to `MoveCapsule` last.

Swimming, flying and root motion aren't there yet.
:::

## Hitting what a player saw

A player aims at where the others were a moment ago, because of the network's delay. To check a shot against that
moment, keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw it. Bodies with
no history (walls, the floor) stay solid, so a shot can't pass through them.

1. Set how far back the history goes, in seconds (below).
2. Mark the bodies that can be shot as rewound.
3. In the shooter's simulated code, ask for the world at its owner's view time and cast there. It is none where that
   is longer ago than the history keeps.

```csharp unity
[assembly: Settings(maxRewind = 0.5f)]

public class Shooter : SimulatedIdentity
{
    public bool hitAny;

    [Simulate]
    void Fire()
    {
        if (!Input.GetKeyDown(KeyCode.F)) return;
        if (!PurrPhysics.Rewind(out var world)) return;     // too long ago
        hitAny = world.Raycast(transform.position, transform.forward, out var hit, 50f);
    }
}
```

```gdscript godot file=marksman.gd
class_name Marksman
extends SimulatedRigidBody3D

var hit_y := 0.0


#@simulate
func _fire(_delta: float) -> void:
	var space := Simulated.rewind_3d()
	if space == null:
		return                                  # too long ago, or Max Rewind is 0
	var shot := space.intersect_ray(PhysicsRayQueryParameters3D.create(position, position + Vector3.FORWARD * 50.0))
	if shot:
		hit_y = shot.position.y
```

```csharp godot-csharp file=Marksman.cs
[assembly: Settings(maxRewind = 0.5f)]

public partial class Marksman : SimulatedRigidBody3D
{
    public bool HitAny;

    [Simulate]
    void Fire()
    {
        var space = Simulated.Rewind3D();
        var ray = PhysicsRayQueryParameters3D.Create(Position, Position + Vector3.Forward * 50f);
        var shot = space.IntersectRay(ray);
        HitAny = shot.Count > 0;
    }
}
```

```ts web
import { after, Physics3D, simulate, Simulated, Stages, Vec3 } from "@purrnet/cheetah";

export class Marksman extends Simulated {
    hitAny = false;

    @simulate @after(Stages.Physics) fire(body: Physics3D.Body) {
        const from = body.position;
        const shot = Physics3D.raycast(from, from.add(new Vec3(0, 0, -50)), { ignore: this, rewind: true });
        this.hitAny = shot !== null;
    }
}
```

```cpp unreal
// Project Settings > Plugins > PurrNet Cheetah > Max Rewind: 0.5
UCLASS()
class AShooter : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() bool bHitAny = false;

	SIMULATE(WithOwner) void Fire()
	{
		if (!Input::WasKeyJustPressed(EKeys::F)) return;
		FMatchRewind Past;
		if (!Match::Rewind(Past)) return;     // too long ago
		FHitResult Hit;
		const FVector From = GetActorLocation();
		bHitAny = Past.LineTrace(Hit, From, From + GetActorForwardVector() * 5000, this, ECC_Pawn);
	}
};
```

:::unity
`[assembly: Settings(maxRewind = 0.5f)]`, or **Max rewind** in **Project Settings > PurrNet Cheetah > Match**, keeps half a
second. Tick **Rewind** on each `PurrRigidbody` or
`PurrCharacterController` that can be shot (or set `rb.rewind = true` in simulated code). `PurrPhysics.Rewind(out var
world)` takes the owning player's view time; `PurrPhysics.Rewind(time, out var world)` one your input carries (a
`ViewTime` parameter of the method). The rewound `world` asks `Raycast`, `RaycastAll`, `Linecast`, `SphereCast`,
`BoxCast`, `CapsuleCast` and their `All` forms, `OverlapSphere`, `OverlapBox`, `OverlapCapsule`, `CheckSphere`,
`CheckBox` and `CheckCapsule`, as `Physics` does.
:::

:::godot
Set **Project Settings > Cheetah > Max Rewind** to the seconds to keep (0, the default, keeps none). Tick **Rewind** in
the Inspector of each `SimulatedRigidBody3D`, `SimulatedAnimatableBody3D` or `SimulatedCharacterBody3D` that can be
shot (or set `rewind = true` in its code). `Simulated.rewind_3d()` is `null` where the view time is too long ago; the
space it gives casts `intersect_ray`, `intersect_shape` and `cast_motion` as the world's does.
:::

:::godot-csharp
`[assembly: Settings(maxRewind = 0.5f)]` keeps half a second. Tick **Rewind** in the Inspector of each body that can be
shot (or set `Rewind = true` in its code). `Simulated.Rewind3D()` gives a space that casts `IntersectRay`,
`IntersectShape` and `CastMotion` at the owner's view time; where that is too long ago, they meet nothing.
:::

:::web
`purr({ maxRewind: 0.5 })` in your Vite config keeps half a second. Give each body that can be shot `rewind: true`, and
pass `rewind: true` to `raycast`, `raycastAll`, `cast`, `castAll` or `overlap`.
:::

:::unreal
Set **Project Settings > Plugins > PurrNet Cheetah > Max Rewind** to the seconds to keep (0 keeps none), and tick
**Rewind** on the Purr Body of what can be shot. A character moved by a Purr Character Movement gets a Purr Body for this,
its Type Kinematic. `Past` has every trace and overlap `Match` has. In a Blueprint: **Match Rewind**, its Past wired to a
**Match Line Trace By Channel**.
:::

:::unity
## Where it behaves differently from Unity

- **The step is the match's tick, not Fixed Timestep.** A `[Simulate]` method runs once a tick, as `FixedUpdate` runs
  once a step, at [the match's tick rate](settings.md#the-tick-rate).
- **When code runs against the step.** A method that changes its `PurrRigidbody` or asks `Physics` runs before the
  physics step, as `FixedUpdate` runs before PhysX's: a push is in this tick's step, and a query sees the world as the
  last step left it. A method that only reads its `PurrRigidbody` runs after the step and reads what this tick's step
  made.
- **`ForceMode.Acceleration` and `VelocityChange` change the velocity at once.** Code that reads `rb.linearVelocity`
  after one in the same tick sees the new speed, where Unity's shows it after the step. `Force` and `Impulse` are
  given at the step, as in Unity. A speed limit is Unity's where it is kept before the push:
  `if (rb.linearVelocity.magnitude > max) rb.linearVelocity = rb.linearVelocity.normalized * max;` and then
  `rb.AddForce(dir, ForceMode.VelocityChange);`, which is what Unity's own code does in the other order.
- **A body turns at most a quarter of a turn a tick**: 78.5 radians a second at 50 ticks a second. A higher Max Angular
  Speed is kept and read back, but turns a body no faster.
- **A kinematic body moves by its velocity.** `rb.linearVelocity = v` on a kinematic body moves it, where Unity's
  ignores it. A moving platform is written with `MovePosition`, as in Unity (A body sent to a place, above). Making a
  body kinematic stops it, as in Unity.
- **Queries meet triggers unless they say `QueryTriggerInteraction.Ignore`.** That is Unity's default setting; the
  project's own **Queries Hit Triggers** isn't read, and the build warns where it is off and your simulated code asks.
- **Static Friction isn't read**: Box3D has one friction, the Dynamic Friction, for a body at rest and one sliding. The build
  warns of a material whose two differ.
- **A falling body is a little behind Unity's**: it has Unity's speed, but the physics takes four steps a tick. After 2
  seconds it's 12 cm less far (0.6%) with no damping, 11 cm (3%) at a Linear Damping of 5 and 8 cm (13%) at 20.
- **A query with no distance reaches 10,000 meters**, where Unity's `Mathf.Infinity` is endless.
- **A cast stops within 5 millimeters of the touch**: a sphere or a capsule that far into what it meets, a box that far
  short (Box3D's tolerance), where PhysX stops at the touch. A `SweepTest` is such a cast too. Along a way that grazes
  a surface the distance is off by more: 3 cm at 11 degrees.
- **A body rests about 5 millimeters higher on a mesh or a terrain than Unity's** (Box3D's contact margin): a ball a
  meter across rests with its center 0.5048 m above a mesh's floor or a terrain's flat, where Unity's rests at 0.5000,
  and a **Convex** crate half a meter high rests with its center 0.2547 m above the floor and 9 mm aside, where Unity's
  rests at 0.2500 right below where it was dropped. A ball rolls down a mesh or a terrain as Unity's does, within 1
  percent: 2.5 m down the mesh's ramp in 6.945 s against 6.900, 5 m down a terrain's slope of 14 degrees in 4.348 s
  against 4.300.
- **The `All` forms give each collider's first hit, nearest first**, where Unity promises no order. As in Unity, a cast
  that starts overlapping a collider meets it in its `All` form at distance 0, its normal against the way and its
  point zero, and passes it by in its single form; a ray never meets what it starts inside.
- **An overlap gives each body once**, as the object of its `PurrRigidbody` (or of its collider, for scenery), where
  Unity's gives each collider: a body of three colliders in the sphere is one element, not three.
- **Scenery is placed by its body.** An object with a collider and no `PurrRigidbody` on it or above it, with nothing
  under it and no script of your game's on it, never moves, so the simulation keeps no Transform of it. What a query met
  there has Unity's `hit.transform.position` and `rotation`, but its `lossyScale` reads 1 and its local values
  (`localPosition`, `localRotation`, `localScale`) read zero. Read the world's values of what a query met.
- **Freeze Rotation locks the world's axes**, where Unity's locks the object's own. For a body that isn't turned they
  are the same. For a barrel on its side they aren't, so choose the axes by the way it lies in the world.
- **`FindObjectsByType<PurrRigidbody>(...)` finds the bodies in the order the simulation keeps them**, the same on
  every machine and every run, where Unity's goes by instance IDs.
- **A CharacterController's `Move` meets the world as the last step left it.** Walkers moved in one tick each meet
  the others where the last step put them, not where an earlier walker's `Move` of this tick did, so the order they
  are moved in changes nothing and the result is the same on every machine, on one thread or many. In Unity a walker
  moved later in a frame meets one moved earlier where it now is.
- **Where a walker stops, against PhysX** (the walker above with the same keys held): the same within 0.1 mm at a
  wall, up a slope of 30 degrees and up a step of 0.25 under its Step Offset of 0.3. At the foot of a slope too steep
  (60 degrees, against a Slope Limit of 45) it stops 2.2 cm short of where PhysX's does (2.678 against 2.700 from the
  same start). Walked off a ledge 2 meters high, it lands a tick later than PhysX's, 15 cm further on at 6 m/s.
- **A `Move` in the match's first tick meets nothing**, as nothing has been stepped yet: a walker standing in the
  scene drops by its first tick's fall (1.25 cm for the walker above), and stands on the ground again from the next.
- **`transform.position = spawn;` on a controller's object moves it**: the next `Move` starts there. Unity's starts
  from where PhysX had it unless the transforms are synced first (`Physics.SyncTransforms()`, the controller off while
  it's set, or **Auto Sync Transforms** on).
- **A tag given in `Awake` is seen by every `Start` of the objects made with it, but not at once.** Each `Start`
  waits until the objects made with it have woken and what their `Awake`s gave is theirs. In the method that gives it,
  though, the tag isn't there yet (`tag = "Dead"; if (CompareTag("Dead"))` is false until the tick ends), where Unity
  has it at once; and a tag given by the `Awake` of an object that another `Awake` makes comes after those `Start`s. A
  tag the scene or the prefab gives is there from the start.
- **A fast body stays in a trigger a tick or two after it has left it.** A body that moves more than a quarter of its
  smallest size in a tick (a crate a meter across falling faster than 12.5 m/s, at 50 ticks a second) is swept, so it
  can't pass through a thin wall, and what the sweep touched counts as inside: `OnTriggerExit` comes a tick or two
  after Unity sends it. A body that moves less leaves when Unity's does.
- **A query meets the layers it asks for, whatever the matrix says**, as in Unity: a layer that meets no other layer
  is still met by a ray of its mask.
- **A query sees bodies where the last step left them**: a body your code moved this tick (`rb.position = ...`) is met
  where it was until the next step, and one spawned this tick from the next tick on.
- **In the match's first tick a query meets nothing**: the scene's colliders enter the simulation's physics at its
  first step, which comes after the first tick's queries; Unity's are in PhysX from the scene's load, so its first
  `FixedUpdate` meets them.
- **A collision message comes after the step that found the touch**, as Unity's does: its contacts are where that step
  left the two, its `impulse` the push that step gave, and `relativeVelocity` how fast the
  two came together (the other's velocity less this one's: up, for an object landing on the floor, as PhysX gives it).
  A body that `MovePosition` moves counts with the speed it was moved at. A `CharacterController` counts as still,
  however fast it walks, as in Unity 6000.3 and newer; Unity 6000.0 counts its walking speed. A contact's point is
  midway between the two surfaces.
- **A trigger's Enter and Exit come a step sooner than PhysX's.** The simulation says each as the step that brought
  the body in or out ends; PhysX finds what is in a trigger from where a step began, and says each a step later. The
  body is in the trigger for as many steps either way (for example, a crate falling through a trigger is heard in
  ticks 31 and 53 here, and in PhysX's steps 32 and 54).
- **Two triggers never meet**, where Unity sends trigger messages between two triggers when one has a `Rigidbody`.
  A trigger with no `PurrRigidbody` meets scenery that overlaps it, where Unity's needs a `Rigidbody` on one of the two.
- **A trigger's message reaches the `PurrRigidbody`'s object before its child collider's**, in the same tick, where
  Unity calls the collider's object first: sending the child's first would cost every game a look at each touch, one
  with no such script too. A script on a child collider's object hears only if it was in the scene or the prefab: one
  added by `AddComponent` there as the game runs hears nothing, nor one on a collider the game's code makes a trigger.
- **A spring rests a little further out than Unity's**: a kilogram on a `PurrSpringJoint` of 50 newtons a meter rests
  0.224 meters below its anchor where Unity's rests 0.221 (its weight's stretch and the Tolerance), and comes back to
  it slowly after it overshoots.
- **A joint to the world in a prefab spawned turned** starts with its anchor turned the prefab's way and its frame
  not, so the joint turns the body back as the game starts: spawn such a prefab unturned, or join it to a body.
- **A joint's Break Force and Break Torque are tested from its sixth physics step.** The simulation's joints settle
  over their first steps, holding more and then less than they will (a hinge holding 9.81 newton meters reads 13.2 at
  its second step), so a joint that would break at once breaks a tenth of a second into the game, five steps after
  Unity's. A joint whose bodies are asleep isn't tested until they wake, as in Unity.
- **A `PurrSpringJoint` pulls harder as it starts**: a kilogram hung from a spring of 100 newtons a meter at its Max
  Distance peaks at 15.25 newtons, a step after Unity's peaks at 12.5, so a Break Force between the two breaks the
  simulation's spring and not Unity's.
- **A joint whose body is turned off** is out of the simulation with it, and back as it was when the body is on again:
  it pulls its object back to where it held it. In Unity, a joint whose Connected Body was turned off holds nothing
  after, and one whose own object was turned off is joined where its object is when it's back.
- **A joint whose Connected Body is destroyed** goes with it, and `GetComponent` finds none after. In Unity the joint
  stays, joined to the world.
- **A joint your code adds** has its **Anchor** at the object's own place unless a line after `AddComponent` sets one;
  Unity may put it elsewhere on the object, so set `anchor` where it matters. An object with no `PurrRigidbody` gets no
  joint (`AddComponent` gives `null`), where Unity's joint adds a `Rigidbody` with it.
- **A hinge's limits are held to 178 degrees either way and kept in order**: a `min` set above the `max` moves the
  `max` with it. A limit is kept in radians, so it may read back a rounding off what was set.
- **A strong motor pushes a hinge past its limit**: a motor much stronger than what holds the bodies at the limit
  turns them a few degrees past it (a door's 1000 newton meters past a limit of 30, to 37). Give a motor the force it
  needs.
- **A motor or a spring past what the physics takes is the most it takes, and the joint stays**: a hinge motor's speed
  or force past 10^12, `Mathf.Infinity` among them, is 10^12; a spring's infinite number is as stiff as a spring gets;
  a number that isn't one leaves what was there before. From the scene or from code.
- **A `PurrCharacterJoint` swings as far any way, and no further than 90 degrees**: `swing1Limit` and `swing2Limit`
  are one cone, the last one set, and read back the same; a swing limit past 90 degrees is held to 90, from the scene
  or from code.
- **A `PurrFixedJoint`'s and a `PurrSpringJoint`'s `axis`** reads (1, 0, 0) whatever was set, as neither turns about
  one.
- **A `PurrSpringJoint` never pushes**: under Min Distance less its Tolerance, PhysX's pushes the two apart and the
  simulation's doesn't, a scene's or one from code.
- **`connectedAnchor` set while Auto Configure Connected Anchor is on** moves the joint, where Unity works it out
  again at its next step. A scene's joint whose Auto Configure is off reads it on from code.

## What Unity sees of the simulation's objects

The package does nothing to Unity's own physics. A simulated object has no `Rigidbody`, so Unity's physics has no
body to move; it steps as your project has it (`Physics.simulationMode` is never set, and nothing calls
`Physics.Simulate`), and a `Rigidbody` of Unity's own falls, bounces and sends its messages as in any Unity project.

What the two share is Unity's colliders. On the `PurrRunner`, **Physics Mirror** says what Unity's own physics sees
of the match's objects:

```csharp unity fragment
runner.physicsMirror = PhysicsMirror.Off;        // the default
runner.physicsMirror = PhysicsMirror.WhenAsked;  // a plain Physics.Raycast finds the match's bodies where they are
runner.physicsMirror = PhysicsMirror.EveryFrame; // ...and the Physics Debugger, in every frame
```

| Physics Mirror | What Unity's physics sees |
|---|---|
| **Off** (the default) | The colliders of an object with a `PurrRigidbody` or a `CharacterController`, on it or above it, are turned off as the object first shows, and cost Unity's physics nothing. A collider with no body (scenery) stays on, the match's and Unity's both: debris, a ragdoll or an effect's `Rigidbody` of Unity's own lands on the level with nothing set up, and passes through what the match moves |
| **When Asked** | Every collider stays on, and Unity is told where the moved ones are as a plain `Physics.Raycast` (or another query) or Unity's own step asks, so a frame that asks nothing pays nothing. Set it where plain C# must meet a simulated body: a cursor's ray onto a unit, a hover outline |
| **Every Frame** | Unity is told in each frame that moved a collider, for the Physics Debugger to be right in every frame, at a cost in each such frame |

Simulated code's queries are the match's own and need no mirror. An object with `UnityOnlyPhysics` or a `Rigidbody`
of Unity's own, on it or above it, has none of its colliders touched, whatever the mirror says.

- **Off is a setting for a game's length.** It is read as each object first shows: changed while the game runs, it
  reaches the objects shown after. Colliders it turned off stay off when the game ends.
- **Under Off, a simulated body's own Unity colliders answer nothing to plain C#**: `collider.bounds` is empty, and
  a plain script's `body.ClosestPointOnBounds(p)` gives back `p`. Simulated code's are the match's and unchanged.
- **Under Off, scenery the simulation turns off stays on for Unity**: a `Collider` your simulated code turns off
  (`GetComponent<Collider>().enabled = false;`) still stops a `Rigidbody` of Unity's own. With the mirror on, each of
  Unity's colliders is off, a trigger, or as big, as the match's is, so a plain `Physics.Raycast` finds what the simulation's does.
- **With the mirror on, a simulated body's colliders are static colliders to Unity**, moved by their Transform each
  frame: a `Rigidbody` of Unity's own resting on one isn't woken or carried along as it moves, and a moved static
  collider costs Unity's physics more than a kinematic body's would.

**A plain script reads the match's body through the `PurrRigidbody`.** In a script that isn't simulated (a HUD, a
camera, a sound) and in a `[View]` method, `body.linearVelocity` (and `velocity`), `angularVelocity`, `position`,
`rotation`, `isKinematic`, `useGravity`, `linearDamping` (`drag`), `angularDamping` (`angularDrag`), `IsSleeping()`,
`mass`, `maxAngularVelocity`, `automaticCenterOfMass` and `centerOfMass` are the match's as the frame shows it, between two ticks as the
object's Transform is, so `body.linearVelocity.magnitude` in a speedometer is the ball's speed:

```csharp unity
public class Speedometer : MonoBehaviour
{
    public PurrRigidbody body;   // set in the Inspector
    public UnityEngine.UI.Text speed;

    void Update() => speed.text = body.linearVelocity.magnitude.ToString("0.0");
}
```

The members the simulation has nothing for (`interpolation`, the inertia, `maxLinearVelocity`) read Unity's default
there. With no game running, each reads what the Inspector has.

**A plain script can't change a simulated body**: it would change it on one machine, and the match is the same on
all of them. A set of one of those members, `AddForce` and the other pushes, `MovePosition`, `MoveRotation`, `Move`,
`Sleep` and `WakeUp` are left undone, and the Console says so once for each member, as an error pointing at the
object: "Plain C# called AddForce on Ball's PurrRigidbody, which the simulation's physics moves: it is left as the
match has it, here and on every machine. Change it in a [Simulate] method of a simulated class on the object
(`GetComponent<PurrRigidbody>()` there), from what an input or a [Command] tells it. Said once".

**A plain script reads the match's live values from a joint too.** On a 3D `PurrJoint`, `currentForce`,
`currentTorque`, and a `PurrHingeJoint`'s `angle` and `velocity` read the match's live values as the frame shows them;
settings mutated in code (such as `motor`) read what the Inspector has. Setting a joint member from plain C# while the
game runs is left undone and reported, as a body's is.

**A plain script's touch message runs only for Unity's own physics.** The simulation sends the marked messages
(Collision and trigger messages, above). A plain script's `OnCollisionEnter` (or another of the six) on a simulated
object, or on one of its colliders' objects, runs only as a `Rigidbody` of Unity's own touches the collider, never
for the match's touches, and the editor says so once for each class as the object first shows, with the
`[On<Events.Touched>, Local]` (or `[On<Events.Parted>, Local]`) method to write in the object's simulated class.

## Not carried yet

One collider's own **Include Layers** and **Exclude Layers**, `AddComponent<PurrConfigurableJoint>()`, a joint the
Inspector names in a field, a terrain's trees, a `MeshCollider`'s `sharedMesh` in simulated code, the inertia tensor,
a Physics Material's Static Friction, the messages for
a script added by code to a child collider's object, a collider's `bounds`, `OnControllerColliderHit`, and Unity's physics following a collider the simulation turns off.
:::

:::godot godot-csharp
## Where it behaves differently from Godot

- **Godot's own physics doesn't move a simulated body.** The runner freezes each `RigidBody3D` it shows and sets its
  place from the match, with the scale the scene gives it.
- **A falling body is a little behind Godot's**: it has Godot's speed, but the physics takes four steps a tick. After 2
  seconds it's 12 cm less far, whatever its Linear Damp.
- **A body turns only so far in a tick**: an eighth of a turn with Godot Physics and in 2D, which let it spin without end
  in Godot. With Jolt Physics it's the project's Max Angular Velocity, up to a quarter of a turn. The default of 2700 degrees
  a second is an eighth of a turn at 60 ticks a second.
- **A cylinder is a hull of 32 points**: its sides are flat between them.
- **Only a static body has a concave shape or a height map**, as Box3D's are static only.
- **A slider doesn't turn about its axis**, and a `Generic6DOFJoint3D` doesn't both move and turn on its free axes:
  Box3D has no such joint.
- **A cone-twist's Bias, Softness and Relaxation, and a 6DOF's ERP, restitution and damping of its limits, aren't
  read**: the match's joints have their own softness. A hinge motor's **Max Impulse** is used as the most torque it
  gives.
- **A body scaled unevenly with a turned shape** is scaled along the body's axes, not the shape's.
- **`intersect_shape`'s `max_results` isn't applied**: it gives every body met. Its result's `shape`, `rid` and
  `collider_id`, `collide_shape`, `get_rest_info` and a query's `margin` aren't carried.
- **`cast_motion`'s two fractions are one**, where the shape first touches; Godot's safe one is a little short of it.
- **A query's fields are read where it is cast**, so one set after a cast counts for the next.
- **A layer read is a 32-bit `int`**: layer 32 doesn't fit.
- **Start a character clear of the floor** by at least the distance it falls in one tick. The first tick has
  no bodies to cast against. With floor snap enabled, a grounded capsule moving level or down can recover
  from a walkable floor overlap. It checks up to one radius above its starting position, at most 25 cm.
  If it stays stuck, horizontal movement can push it backwards. Place it in clear space and reset its
  velocity in a tick without a move.
- **Check the spawn point again when a player joins.** Another rider can move into a spot that was
  clear at startup. Floor snap won't separate two overlapping characters. For two upright capsules
  at the same height with radius 0.4 m each, leave more than 0.8 m between their centers. Choose a
  free spot or wait if all are occupied. Test that each rider lands and can move, even when both
  peers agree on the position.
- **Leave riders room to move aside.** A level box on an `AnimatableBody3D` can push an upright capsule
  as it turns around the vertical axis or moves sideways. The bar keeps its prescribed motion.
  A wall can block the push, and a fast bar can pass through a rider in one physics tick.
  Keep the sweep clear of pinch points and test at the fastest speed the bar can reach.
:::

:::unreal
## Unreal's own collision

The match has collision of its own, made from your components'. Unreal's stays on your simulated Actors too, for what
isn't the match's: your own `LineTraceSingleByChannel`, a component's `OnComponentBeginOverlap`, `OnClicked`, a ragdoll, an
Unreal Character that isn't simulated.

Unreal keeps it where each Actor goes, which is most of what moving one with a mesh costs. If your game asks only the match
(`Match::LineTrace`, `ON(Touched)`, `Input::GetHitResultUnderCursor`), turn it off for all simulated Actors: **Project Settings >
Plugins > PurrNet Cheetah > Unreal Collision**. Your own traces, overlaps and clicks then pass through them, and the match is as it
was. To keep one Actor's, turn it on again in its `BeginPlay`:

```cpp unreal file=Statue.h
UCLASS()
class AStatue : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;

	AStatue()
	{
		Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
		Mesh->SetupAttachment(RootComponent);
	}

	virtual void BeginPlay() override
	{
		Super::BeginPlay();
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);      // this machine's clicks and traces meet it
	}
};
```
:::

:::unreal
## Where it behaves differently from Unreal

- **Chaos doesn't move a simulated body**, so its materials' Raise Mass to Power and its sub-stepping
  aren't there. A body weighs its size times its density: an impulse copied from another project may need another number,
  the Purr Body's `Mass`, or `bVelChange`.
- **A falling body is a little behind Unreal's**: it has Unreal's speed, but the physics takes four steps a tick. After 2
  seconds it's 12 cm less far.
- **A body turns at most a quarter of a turn a tick.** A higher Max Angular Velocity is kept, but turns it no faster: Unreal's
  own 3600 degrees a second is 60 a tick at 60 ticks a second, and at 30 it would be 120, where the body turns 90.
- **An Actor with a Purr Body doesn't have a mesh's triangles.** It needs simple collision, as Unreal's simulated bodies do.
  A simulated Actor with no Purr Body has them, and code may move it, but it doesn't carry what stands on it: a lift needs
  simple collision.
- **A mesh with both simple and complex collision is met by the simple one**, by traces too.
- **Two triggers don't sense each other.**
- **A trace starting inside a shape passes it by.**
- **A body's collision is changed on its Purr Body**, for all its components at once, not on one component.
- **A Physics Constraint's soft limits** are hard ones, and the physical materials painted on a Landscape aren't there.
:::
