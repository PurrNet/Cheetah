---
title: 2D physics
features: [physics-2d]
---

A 2D game's match has a 2D physics of its own (the Box2D package): bodies that move in x and y and turn about z,
the same on every machine, rolled back and replayed with the match, and checked every tick. Bodies, colliders,
queries, touches, joints and layers are what they are in [3D physics](physics.md), with 2D's shapes: boxes, circles,
capsules, polygons and edges. This page says what 2D has of its own.

:::unity
Your scenes keep their `BoxCollider2D`, `CircleCollider2D`, `CapsuleCollider2D`, `PolygonCollider2D`,
`EdgeCollider2D` and Physics Material 2D as you made them, and what the match moves has the package's body beside
them: a `PurrRigidbody2D`, with the fields and members of Unity's `Rigidbody2D`, held by the package's 2D joints.
When purr builds the game it bakes them into the simulation's own 2D physics. A project with both 2D and 3D physics
gets both automatically, and a game can be its scenes alone: objects with these and no script of yours build and
play. Unity's own 2D physics is left as your project has it: a `Rigidbody2D` of Unity's own is Unity's, and the match
has nothing of its object.

This page says what is taken, what is left to Unity and what to do instead, and where the simulation behaves
differently from Unity's own 2D physics.
:::

:::godot godot-csharp
You make the bodies with Godot's 2D nodes, as for [3D](physics.md): extend `SimulatedRigidBody2D`,
`SimulatedAnimatableBody2D`, `SimulatedCharacterBody2D` or `SimulatedArea2D`, add `CollisionShape2D` and
`CollisionPolygon2D` children, and set the Inspector as usual. Plain `StaticBody2D` and `TileMapLayer` nodes of your
main scene are in the match by themselves. A game has 2D physics or 3D, not both. **Distances are pixels, as in
Godot**: 100 pixels are a meter, and gravity is the project's 2D gravity (980 pixels a second squared, downward). A
place and a rotation are Godot's, y down.
:::

:::godot
Choose the script base by how the object moves and which signals it needs.

| Script base | Move it in a simulated tick | `body_entered` and `body_exited` |
|---|---|---|
| `SimulatedRigidBody2D` | Set `linear_velocity` or `angular_velocity`, or push it with `apply_central_impulse()` | Yes |
| `SimulatedAnimatableBody2D` | Set `position` and `rotation` | No |
| `SimulatedCharacterBody2D` | Set `velocity` and call `move_and_slide()` | No. Inspect slide collisions after the move |
| `SimulatedArea2D` | Set `position` to move the detection zone | Yes |

For a pinball flipper, change the animatable body's `rotation` each tick. Its moving shape can push the
ball. To give the ball an extra kick, hear `body_entered` on the rigid ball and apply the impulse
there when the other body is a flipper.

A `SimulatedRigidBody2D` uses the Inspector's **Mass** in physics. Unlike a `SimulatedRigidBody3D`,
its simulated methods can't read `mass` or `self.mass` (PGD0018). To compute a force from an
acceleration, declare `@export var pod_mass := 1.5` and use `apply_central_force(accel * pod_mass)`.
Set **Mass** to 1.5 too. These values are independent, so update both when tuning the body.
:::

:::web
You put a `Physics2D.Body` and its colliders on an entity with `defineEntity`, as in 3D; a game has `Physics2D` or
`Physics3D`, not both. Distances are meters, y up,
and gravity is `Physics2D.gravity` (`(0, -10)` by default). `@purrnet/three` shows a 2D body at `(x, y, 0)`, turned
about z, and `@purrnet/pixi` and `@purrnet/phaser` show it in pixels.

## Count in pixels

A game made with Phaser or PixiJS can count as its page does, in pixels with y down. Turn it on for the whole game in
`vite.config.ts`:

```ts web fragment
plugins: [purr({ pixels: true })],
```

- **100 pixels are a meter.** Gravity is `(0, 1000)`, and `hitSpeed` and `bounceSpeed` are 100 pixels a second.
- **Places, speeds and angles are your sprite's.** A speed of `(0, 50)` goes down, and a `spin` above 0 turns clockwise.
- **Leave `pixelsPerUnit` out** of `Simulation.load`.
- **A `density` is for a square pixel.** Leave it out, or write `0.0001` where you would write `1` in meters. A joint's forces
  are 100 times as large as in meters, and its torques 10,000 times.
- **A tilemap's first row is its top one.** A `ChainCollider` that is ground has its `points` from left to right; in meters they
  go from right to left.
- **Distances in settings are pixels too.** Set `Chunks.size` if you use [chunks](chunks.md), like `1600`, and
  `predictionRange` if you use one, like `4000`.
- **`Vec3.up` is still `(0, 1, 0)`**, which is down on the page.

`@purrnet/three` and `@purrnet/babylon` show matches in meters only.
:::

## Bodies and colliders

```csharp unity
public class Jumper : SimulatedIdentity
{
    public bool wantsToJump;

    [Simulate]
    void Jump()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        if (wantsToJump)
            rb.AddForce(Vector2.up * 5, ForceMode2D.Impulse);
    }
}
```

```gdscript godot file=jumper.gd
class_name Jumper
extends SimulatedRigidBody2D

var wants_to_jump := false


#@simulate
func _jump(_delta: float) -> void:
	if wants_to_jump:
		apply_central_impulse(Vector2.UP * 500.0)
```

```csharp godot-csharp file=Jumper.cs
public partial class Jumper : SimulatedRigidBody2D
{
    public bool WantsToJump;

    [Simulate]
    void Jump()
    {
        if (WantsToJump)
            ApplyCentralImpulse(Vector2.Up * 500f);
    }
}
```

```ts web
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2 } from "@purrnet/cheetah";

export class JumperState extends Simulated {
    wantsToJump = false;

    @simulate jump(body: Physics2D.Body) {
        if (this.wantsToJump) body.impulse = new Vec2(0, 5);
    }
}

export const Level = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({
        columns: 10, rows: 2, tileSize: new Vec2(1, 1), offset: new Vec2(-5, -2),
        solid: [1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1],
    }),
});

export const Jumper = defineEntity({
    state: JumperState,
    body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

export class Stage extends Simulated {
    @on(Events.Started) static build() {
        Level.spawn({ position: new Vec2(0, 0) });
        Jumper.spawn({ position: new Vec2(0, 3) });
    }
}
```

:::unity
### The match's body: `PurrRigidbody2D`

Add Component > PurrNet Cheetah > Purr Rigidbody 2D, beside Unity's 2D colliders. It has the fields of Unity's
`Rigidbody2D` in the Inspector and its members in code, and the object has no body in Unity's own 2D physics:
nothing of Unity's moves it, and the simulation's physics does, as on this whole page. The package's joints are named
the same way, Purr before Unity's name, each with the fields of Unity's: `PurrHingeJoint2D`, `PurrFixedJoint2D`,
`PurrDistanceJoint2D`, `PurrSpringJoint2D`, `PurrSliderJoint2D`, `PurrWheelJoint2D`, `PurrFrictionJoint2D` (Joints,
below).

In an editor script, add the simulated script and collider first. A required component may already have
appeared on the object. Reuse it before setting its fields, and do the same for any joint you configure.

```csharp unity fragment
// go is the GameObject being prepared for the scene or prefab.
var body = go.GetComponent<PurrRigidbody2D>();
if (body == null) body = go.AddComponent<PurrRigidbody2D>();
body.gravityScale = 0f;
```

If setup fails with a null reference after `AddComponent`, look for Unity's preceding “already added”
message. A second attempt to add the same body can return null.

**Objects made with Unity's own** are made the package's by a right-click: on the object in the Hierarchy, PurrNet
Cheetah > Make Bodies Simulated (the objects selected and everything under them), or on the `Rigidbody2D` or the
joint itself in the Inspector, Make Simulated (PurrRigidbody2D), (PurrHingeJoint2D) and so on (that object alone).
Each `Rigidbody2D` and 2D joint of Unity's becomes the package's of its name with its values, and so does what a joint
holds them to; Undo brings them back. What it leaves, what a prefab's variants keep, and the editor script's form, are
[the 3D page's](physics.md).

**A `Rigidbody2D` of Unity's own is Unity's physics'.** Its object and everything under it stay Unity's: the match
has no body for it and none of those colliders, and Unity's 2D physics moves it as in any Unity project. Use it for
what only this machine shows (debris, a ragdoll after death). Unity's own 2D joints hold Unity's own bodies and
aren't read. The build says nothing of one, but where it surely isn't meant:

| You have | The build says |
|---|---|
| A `Rigidbody2D` and a `PurrRigidbody2D` on one object | A warning: Unity's physics moves the `Rigidbody2D`, so the object's physics stays Unity's own and the `PurrRigidbody2D` is left out of the simulation. Remove the `Rigidbody2D` for the match to have the body, or the `PurrRigidbody2D` to keep it Unity's |
| A Dynamic `Rigidbody2D` on an object the match places (one with a `PurrEntity` or a simulated class) | A warning: Unity's physics and the match both move it. Make it a `PurrRigidbody2D` (the right-click above), or to keep the `Rigidbody2D` for what only shows, make it Kinematic (its **Body Type**) |
| A simulated class whose code reaches its body, on an object whose body, or one above it, is Unity's own | An error, naming the object and the right-click above |

`UnityOnlyPhysics` keeps an object's colliders, and those under it, Unity's own where it has no such body.

### What purr bakes

| In Unity | In the simulation |
|---|---|
| An object with a `PurrRigidbody2D` | An entity with a body, of its **Body Type**: dynamic, kinematic or static |
| A `Rigidbody2D` of Unity's own, its colliders and everything under it | Nothing: Unity's 2D physics has them (above) |
| **Simulated** off | A body out of the physics, as Unity's: nothing meets it, no query finds it, nothing moves it. Its code can put it back in (`rb.simulated = true;`) |
| **Gravity Scale** | The same |
| **Linear Damping** and **Angular Damping** (Linear Drag and Angular Drag before Unity 6) | The same damping |
| **Sleeping Mode** | Never Sleep: the body never sleeps. Start Asleep: it starts asleep |
| **Collision Detection** Continuous | A bullet: swept against every body, other Continuous ones included. Turn it on for whichever body is fast. A Discrete body is swept against scenery all the same (below) |
| **Constraints**: Freeze Position X, Y | The body doesn't move along that axis, whatever pushes it |
| **Constraints**: Freeze Rotation | The body doesn't turn |
| **Use Auto Mass** on, and each collider's **Density** | The same densities: the body weighs what Unity weighs it, and turns as its colliders make it |
| **Mass** (Use Auto Mass off) | The same mass, spread over the colliders by their densities as Unity spreads it, so the body turns as in Unity |
| `BoxCollider2D` | A box, with its **Offset** and **Size**, sized by the object's scale; turned against its body, or with an **Edge Radius**, a four-cornered polygon, rounded by the radius. With **Auto Tiling** on, as large as its Sliced or Tiled sprite is drawn in the Inspector: one whose **Size** a plain script changes later is drawn larger, and the box stays |
| `CircleCollider2D` | A circle, its **Radius** by the larger of the object's x and y scale |
| `CapsuleCollider2D` (Vertical or Horizontal) | A capsule, its **Size** by the object's scale; one no longer than it's wide is a circle, as in Unity |
| `PolygonCollider2D` | Its paths, with its **Offset** and the object's scale and turn, cut into convex pieces of up to eight corners, as Unity cuts them: a path inside another is a hole, a path inside a hole an island. Each piece is one more part of the body |
| `EdgeCollider2D` | A segment from each point to the next, solid from both sides, as Unity's; with an **Edge Radius**, a capsule of that radius on each. It weighs nothing, as in Unity: a body of edges alone falls by its **Mass** |
| A **Physics Material 2D**, the collider's, or else its `PurrRigidbody2D`'s | Its **Friction** and **Bounciness**, and its **Friction Combine** and **Bounce Combine**: how it mixes with the other collider's, as in Unity. Unity's defaults are **Mean** for friction (the square root of the two multiplied) and **Maximum** for bounciness |
| Several colliders of one kind on an object | Each one: the first in the Inspector is the object's, and each after it one more part of the body |
| A collider of several shapes: a `PolygonCollider2D` that isn't convex, an `EdgeCollider2D` of several segments, a tilemap's, a composite | One collider to your code, as in Unity: a query gives it once, at the nearest of its shapes, `hit.collider` is the same whichever of them it met, and what slides along it or falls through it hears one Enter and one Exit |
| **Is Trigger** | A sensor: bodies pass through it. Beside a solid collider it weighs nothing, as in Unity |
| A collider on a child of a `PurrRigidbody2D`'s object, at any depth | A part of that body, placed and turned as the child and the objects between put it, and where simulated code moves or turns one of those (`stick.transform.localPosition = reach`), the part goes with it from the next step, as in Unity. The child needs no `PurrRigidbody2D` of its own: one that has one is a body by itself (below) |
| A collider with no `PurrRigidbody2D` on or above it | Scenery: a static body. Where your code moves or turns its object or one above it (`transform.position += ...`, `transform.rotation = ...`), the body goes where the Transform is at each step, as Unity moves the collider: what rests on it is woken, pushed up or left to fall after it, and isn't carried along, as in Unity. A static `PurrRigidbody2D` goes where its Transform goes too, and where your code sets its `position` or `rotation`, its Transform goes there |
| A `TilemapCollider2D` or `CompositeCollider2D`, in a scene or a prefab | Its shapes, exported by the editor as it builds the game. Where simulated code changes the tiles, its colliders follow ([Tilemaps](tilemaps.md)) |
| A `CompositeCollider2D` on a body that moves | One body of its merged shapes: give the object a `PurrRigidbody2D` (Make Simulated does). Unity's `Rigidbody2D` stays beside it, because the composite requires one, and the match doesn't use it |
| **Fixed Timestep** (Project Settings > Time) | Nothing: it is only for Unity's own physics. The match steps at [its tick rate](settings.md#the-tick-rate) |
| **Gravity** and **Bounce Threshold** (Project Settings > Physics 2D) | The same, set as the match starts |
| **Max Translation Speed** and **Max Rotation Speed** (Project Settings > Physics 2D) | How far a body moves and turns in a step at most, as in Unity, up to a quarter of a turn and 400 meters a second |
| **Linear Sleep Tolerance** (Project Settings > Physics 2D), where you changed it | The speed a body falls asleep below, but at least 5 centimeters a second where you raised it |
| The object's **Layer**, and Physics 2D's **Layer Collision Matrix** | The same: each collider meets what its layer's row meets (Layers, below) |
| `PurrHingeJoint2D`, `PurrDistanceJoint2D`, `PurrSpringJoint2D`, `PurrFixedJoint2D`, `PurrSliderJoint2D`, `PurrWheelJoint2D`, `PurrFrictionJoint2D` | The same joint, between the same bodies or the body and the world (Joints, below) |

A collider with no material, of its own or its `PurrRigidbody2D`'s, has the project's **Default Material** (Project
Settings > Physics 2D), or else Unity's own: a friction of 0.4 and no bounce. A body moves in x and y and turns about z; its
object's z stays where you put it. An inactive object and a
disabled collider are left out, and a body that isn't **Simulated** is out of the physics until its code puts it in.
An object with `UnityOnlyPhysics` or a `Rigidbody2D` of Unity's own, and everything under it, stays Unity's own. An
`Animator` or `Animation` of Unity's moves no collider in the match, and the build warns of one that would, as
[in 3D](physics.md#what-purr-bakes).

Colliders are as large as their objects are, as Unity's: `transform.localScale = ...` in simulated code, on an object
or one above it, sizes them from the next step, as the match goes or on the lines right after an `Instantiate`; an
**Edge Radius** keeps its size. A scale of -1 on an axis mirrors them, as a character that turns around; at 0 they
meet nothing, and are back once it's larger. A `PurrRigidbody2D` keeps its speed and its **Mass**, or with **Use Auto
Mass** weighs what its colliders do at their new size. A collider on an animated bone goes with its animation, and so
does a kinematic `PurrRigidbody2D` on one ([Animation the match depends on](animator.md)).

A `transform.position` or `transform.rotation` written in simulated code on a `PurrRigidbody2D`'s object puts the body
there at the next step, its speed kept, as Unity's does; in a tick that also sets `rb.position` or `rb.rotation`, those
win.

**A `PurrRigidbody2D` under another object goes along where code moves that object**, as in Unity, whatever its **Body
Type**. After `car.transform.position = start` the car's wheels are at the start too from the next step, each at the speed
it had. A turn or a scale of the object takes them along as well, and so does `SetParent(hand, false)`.

Where physics moves the object (a speed, a force, `MovePosition`), the bodies under it stay behind. Hold them to it with a
joint, or give the child colliders and no `PurrRigidbody2D`. In Unity, a kinematic one goes along there too.

**Not carried yet, and said as a warning of the object when the game is built** (the rest of the game still builds
and plays):

| You have | What happens, and what to do |
|---|---|
| `CustomCollider2D` | Left out of the simulation. Use `BoxCollider2D`, `CircleCollider2D`, `CapsuleCollider2D`, `PolygonCollider2D` and `EdgeCollider2D` in its place |
| A joint's **Break Action** set to Ignore or Callback Only | It never breaks (`Destroy` and `Disable` break as in Unity; `OnJointBreak2D` isn't carried yet) |
| A `PurrHingeJoint2D`'s **Angle Limits** past 178 degrees either way | Held to 178: the simulation's hinge limits stay within a half turn |
| A joint whose **Connected Rigid Body** UnityOnlyPhysics keeps, or is inactive, not **Simulated**, the joint's own, or in another scene or prefab | The bodies aren't joined. Put UnityOnlyPhysics on both, or connect it to a body of the simulation's in the same file |
| A `TargetJoint2D` | Nothing pulls the body to its Target. In its place, in a `[Simulate]` method: `rb.AddForce((target - rb.position) * pull - rb.linearVelocity * damping)` |
| A `RelativeJoint2D` | The two bodies aren't held at their offset. Use a `PurrFixedJoint2D`, whose **Frequency** holds their turn softly |
| A `SurfaceEffector2D`, `AreaEffector2D`, `BuoyancyEffector2D` or `PointEffector2D` | It does nothing to the bodies it touches. In its place, give the object a class that adds `other.gameObject` to a `List<GameObject>` in `OnTriggerEnter2D` (a surface: `collision.gameObject` in `OnCollisionEnter2D`), removes it in the Exit message, and in a `[Simulate]` method pushes each one's `PurrRigidbody2D` (`var rb = go.GetComponent<PurrRigidbody2D>();` then `rb.AddForce(...)`; a surface sets its `linearVelocity` along it) |
| A Physics Material 2D that isn't in the project or its packages | The collider is as one with none |
| A `BoxCollider2D` with **Auto Tiling** whose **Size** covers only part of its sprite | One box around all the tiles, where Unity has gaps between them. Set its Size to the whole sprite's, or turn Auto Tiling off and set its Size and Offset yourself |
| A `PolygonCollider2D` with **Auto Tiling** | Its own path alone, not tiled or stretched with its sprite. Turn Auto Tiling off and draw its path around the whole sprite |
| A `PolygonCollider2D` whose path crosses itself or another | It's cut into convex pieces as far as can be, and some of what it fills may be left out. Make each path one that crosses no path |
| A `PolygonCollider2D` no wider anywhere than a centimeter | Box2D makes nothing of it: it's left out. Give it a path around some room |
| An `EdgeCollider2D`'s **Use Adjacent Start Point** or **End Point** | Not read: a body sliding off an end can catch on its corner. Turn them off |
| **Layer Overrides**, on a collider or a `PurrRigidbody2D` | It meets what its layer's row of the Layer Collision Matrix says. Set Include and Exclude Layers to Nothing and the others to Everything, and put the object on a layer that meets what it should |
| Any other setting you changed that does nothing in the match, such as the project's **Velocity Iterations** | It does nothing. Reset it |
| **Use Full Kinematic Contacts** | The kinematic body meets dynamic bodies alone. Turn it off |
| A `PurrRigidbody2D` on an object turned about X or Y | It starts where Unity has it, and as it moves its object shows its turn about z alone. Flip its sprite (the `SpriteRenderer`'s Flip) or a child object rather than turn the body's |

In each case putting `UnityOnlyPhysics` on the object keeps its physics Unity's own instead.

Each tile of a `TilemapCollider2D` with no `CompositeCollider2D` is its own polygon, so a sharp `BoxCollider2D` (an
**Edge Radius** of 0) sliding flat across the tiles can catch on the seams between them. Add a `CompositeCollider2D` on
the tilemap, or give what slides a small **Edge Radius**, a `CircleCollider2D` or a `CapsuleCollider2D`.

### Your object's `PurrRigidbody2D` in simulated code

In a `[Simulate]` method, `GetComponent<PurrRigidbody2D>()` is the object's own body (above). A class whose code
reaches its `PurrRigidbody2D` needs one on its object: the build stops with an error naming the object where it has
none, and adding the script in the Inspector adds a `PurrRigidbody2D` for you. Angles are Unity's: `rotation` in
degrees, `angularVelocity` in degrees a second, and `AddTorque` as Unity takes it. A plain script (a HUD) reads the
body's live `position`, `rotation`, `linearVelocity`, `angularVelocity` and other properties directly from the
`PurrRigidbody2D`; what it sets or pushes is left undone and reported once.

**Taken:** `linearVelocity` (`velocity`), `linearVelocityX` and `linearVelocityY` (`velocityX`, `velocityY`),
`angularVelocity`, `position`, `rotation`, `linearDamping` (`drag`), `angularDamping` (`angularDrag`),
`gravityScale`, `freezeRotation`, `bodyType`, `isKinematic`; `constraints`, read and set, with `|=`, `&=` and `^=` too
(`rb.constraints = RigidbodyConstraints2D.FreezePositionX;`: an axis frozen stops along it at once); `simulated`, read
and set (out of the physics, it keeps its speeds and goes on with them when it's back, from where it is);
`collisionDetectionMode` and `sleepMode` set to a value written out (`rb.sleepMode =
RigidbodySleepMode2D.NeverSleep;`); `AddForce`, `AddForceX`, `AddForceY`, `AddRelativeForce`, `AddRelativeForceX`,
`AddRelativeForceY` and `AddTorque` in both `ForceMode2D`s; `SetRotation`, `Sleep`, `WakeUp`, `IsSleeping`, `IsAwake`,
`GetPoint`, `GetRelativePoint`, `GetVector` and `GetRelativeVector`; `MovePosition`, `MoveRotation` and
`MovePositionAndRotation` (A body sent to a place, below); `AddForceAtPosition` in both
`ForceMode2D`s, `GetPointVelocity`, `GetRelativePointVelocity`, and `centerOfMass` and `worldCenterOfMass` read
(Pushes at a point, below); `mass` and `inertia`, read and set (A body's mass, below).

**Refused, PCS0533, each with what to write:**

| You write | Instead |
|---|---|
| `useAutoMass`, and `centerOfMass` set | Set them in the Inspector (the center of mass is where the colliders put it, which reading `centerOfMass` gives); with Use Auto Mass off, set `mass` from code |
| `GetAttachedColliders`, and `Overlap` from a place and an angle | Not yet (`IsTouching`, `IsTouchingLayers` and `GetContacts` are the simulation's: "Touches", below; `OverlapPoint`, `ClosestPoint` and `Distance` too: "Points and distances"; `Cast`: "Casts of a collider"; `Overlap` where it is: "Contact filters") |
| `Cast` from a place and an angle | `rb.Cast(direction, hits, distance)`, or with a filter (Contact filters, below), from where it is |
| `includeLayers`, `excludeLayers`, `useFullKinematicContacts` | Set them in the Inspector |
| `sharedMaterial` | Give the collider its own: `GetComponent<Collider2D>().sharedMaterial = ice;` ("A collider's material and offset", below) |
| Reading `interpolation`, or setting it inside an expression or from a call | Nothing: the runner shows every simulated object between ticks itself, and a set of its own (`rb.interpolation = RigidbodyInterpolation2D.Interpolate;`) is accepted and does nothing |
| `totalForce`, `totalTorque` | Keep what you add in a field |
| Reading `collisionDetectionMode` or `sleepMode`, or setting one from a variable | Set it to a value written out |
| A `ForceMode2D` kept in a variable | Say it where the push is (`ForceMode2D.Impulse`) |
| A field of type `RigidbodyType2D` (PCS0300) | Keep a `bool` and set `rb.bodyType` from it |

**Kept in a field, and another object's.** A field your class keeps its own object's body in, as Unity's tutorials
write it, is that body:

```csharp unity
public class Runner : SimulatedIdentity
{
    public float speed = 4;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void FixedUpdate()
    {
        rb.linearVelocity = new Vector2(speed, rb.linearVelocity.y);
    }
}
```

To pass a body's value to Unity's presentation objects (such as an `Animator`), wrap it in `View(() => ...)` or read
it in a `[View]` method: `View(() => animator.SetFloat("Speed", Mathf.Abs(rb.linearVelocity.x)));` hands the Animator
the speed at that line (a bare Unity presentation call in a simulated method is refused, PCS0548). The body itself
can't be captured by a `View(...)` (PCS0544): read what you need of it (`rb.linearVelocity`), or take
`PurrRigidbody2D rb` as a parameter of a `[View]` method.

Any other `PurrRigidbody2D` is another object's, and its code reads and changes it as yours: a field the Inspector
fills (`public PurrRigidbody2D target;`, which the build checks names an object with one), or one your code asks for:

| The body of | Is |
|---|---|
| Another object | `other.GetComponent<PurrRigidbody2D>()`, or `if (other.TryGetComponent(out PurrRigidbody2D body)) ...` |
| What touched, in `OnCollisionEnter2D(Collision2D collision)` | `collision.gameObject.GetComponent<PurrRigidbody2D>()` |
| What a ray met | `hit.transform.GetComponent<PurrRigidbody2D>()` |
| The body a collider is on, its own object's or one above it (a trigger's `other`, an overlap's, `hit.collider`, a contact's `collider`) | `other.GetComponentInParent<PurrRigidbody2D>()` |

Each is none (`== null`) for scenery, a collider with no `PurrRigidbody2D` on or above it. A change to another
object's body is a line of its own (`target.AddForce(push, ForceMode2D.Impulse);`), and a method that makes one runs
before the physics step, as one that changes its own does.

| You write | Instead |
|---|---|
| A field the Inspector shows (public, or `[SerializeField]`) that your code also gives its own object's body, only under an `if` or outside `Awake`, `Start` and the `[On<Events.EarlySpawned>]` / `[On<Events.Spawned>]` methods (PCS0533) | Keep it out of the Inspector (`[NonSerialized]`, or private), or give it the object's own in one of those on a line of its own |
| `rb = GetComponent<PurrRigidbody2D>()` inside a larger expression, of a field that keeps the object's own (PCS0533) | A line of its own |
| A change to another object's body inside a larger expression (PCS0528) | A line of its own, with the value in a local first |
| `new PurrRigidbody2D()` (PCS0533) | Give the object one in the Inspector |

#### Unity's own `Rigidbody2D` and joints in simulated code

Unity's `Rigidbody2D` and 2D joints are the bodies and joints of Unity's own physics, which the match doesn't have,
and nothing turns one into the package's but that right-click. Simulated code that names one, or reaches one through
a member of Unity's, is refused with the line to write:

| You wrote | Write instead |
|---|---|
| `GetComponent<Rigidbody2D>()`, and `GetComponentInParent`, `GetComponentInChildren`, `TryGetComponent`, `AddComponent`, `FindObjectsOfType` of it (PCS0510) | `GetComponent<PurrRigidbody2D>()` |
| A field, a local or a parameter of type `Rigidbody2D`, `new Rigidbody2D()` (PCS0533) | `PurrRigidbody2D` |
| `collision.rigidbody` (PCS0533) | `collision.gameObject.GetComponent<PurrRigidbody2D>()` |
| `hit.rigidbody` (PCS0533) | `hit.transform.GetComponent<PurrRigidbody2D>()` |
| `other.attachedRigidbody`, of any collider (PCS0533) | `other.GetComponentInParent<PurrRigidbody2D>()` |
| A contact's `rigidbody`, `collision.GetContact(0).rigidbody` (PCS0533) | `collision.GetContact(0).collider.GetComponentInParent<PurrRigidbody2D>()` |
| `collision.otherRigidbody`, a contact's `otherRigidbody` (PCS0533) | `GetComponent<PurrRigidbody2D>()`: it is this object's own |
| `Physics2D.GetContacts(rb, ...)`, `Physics2D.ClosestPoint(p, rb)` of a body: Unity's statics take Unity's own `Rigidbody2D`, and no `PurrRigidbody2D` | The body's own member: `rb.GetContacts(...)`, `rb.ClosestPoint(p)` |
| `HingeJoint2D` and the other Unity 2D joints (PCS0510, PCS0533) | `PurrHingeJoint2D` and the other package 2D joints: `GetComponent<PurrHingeJoint2D>()` (Joints, below) |

Each is said once, where the value is declared. A `[View]` method and a `View(() => ...)` are plain C#, this
machine's own, where a `Rigidbody2D` is Unity's.

### A body sent to a place

`rb.MovePosition(p)`, `rb.MoveRotation(angle)` and `rb.MovePositionAndRotation(p, angle)` in a `[Simulate]` method
(or `FixedUpdate`) send the object's own `PurrRigidbody2D` where Unity's 2D sends it, over the tick's physics step:

```csharp unity
public class Lift : SimulatedIdentity
{
    PurrRigidbody2D rb;
    void Awake() => rb = GetComponent<PurrRigidbody2D>();

    [Simulate]
    void FixedUpdate() => rb.MovePosition(rb.position + Vector2.right * 2.5f * Match.fixedDeltaTime);
}
```

- **The body, Kinematic or Dynamic, is given the speeds that take it there** in the step, and after it gets back the
  ones it had: a body going along goes on as it went. What rides a moving platform goes with it, and what is in its
  way is pushed.
- **A Kinematic body is exactly where it was sent** after the step. A Dynamic one is where the step took it: gravity
  pulls on it in that step too, and what is in its way stops it.
- **A body is turned about its center of mass**, as Unity turns one: a Dynamic body whose collider is off its
  object's place swings its place round its center. A Kinematic body's center is its place.
- The angle is in degrees, or a `Quaternion`'s turn about z. A `MovePosition` and a `MoveRotation` in one tick are
  one move; the last of each wins.
- The method runs before the step, as `FixedUpdate` runs before Unity's 2D physics, so the body is there after this
  tick.
- **Another object's body** is sent the same way: `public PurrRigidbody2D lift;` and `lift.MovePosition(p)`.
- The build gives each object of the class a small record of where it is sent, from the start, so sending costs
  nothing more than setting a value. Where your code sends another object's body, every body of the game has one,
  since any may be the one: under a thousandth of a millisecond a tick for a thousand bodies. A game that never
  does pays nothing.

### Turning a collider off, or making it a trigger

Your code turns a collider off and on as in Unity, your object's own or another's, and reads whether it is on:

```csharp unity
public class Enemy2D : SimulatedIdentity
{
    public void Die()
    {
        GetComponent<Collider2D>().enabled = false;
    }

    public void Open()
    {
        GetComponent<Collider2D>().isTrigger = true;
    }
}
```

Another object's, one collider at a time where it has several:

```csharp unity
public class Bridge2D : SimulatedIdentity
{
    public PolygonCollider2D planks; // another object's, set in the Inspector
    public bool broken;

    [Simulate]
    void Watch()
    {
        if (broken && planks != null)
            planks.enabled = false;  // that collider alone, if its object has others
    }
}
```

While it is off nothing meets it and no query finds it: it falls through the floor, its touches end (with their
`OnCollisionExit2D`), and a body asleep on it wakes. On again, it meets what its layer meets, the layer it has then.
`collider.enabled` reads whether it is on, of any `Collider2D` (its own, a field's, one a query or a touch gave).
`GetComponent<Collider2D>()` is the object's first collider whatever its kind, `GetComponent<BoxCollider2D>()` its first
of that kind, and either is none (`== null`) where it has none. A collider can be kept in a field, a list or a local, and
the Inspector can fill the field. One that is off in the scene, that your code could turn on, starts off.

Each collider has a switch of its own, whatever others its object has, and one of several shapes (a `PolygonCollider2D`,
an `EdgeCollider2D` of many points, a tilemap's) changes whole. For that the simulation keeps each collider after an
object's first apart, which costs a little at every tick (0.47 microseconds each on our machine, at rest): on the objects
of a class that changes its own colliders, or on every object if your code changes other objects'. With the runner's
Physics Mirror on, each of Unity's own colliders follows, so a plain script's `Physics2D.Raycast` misses one that is off.

A collider that is off, or a trigger, weighs nothing, as in Unity: the body's center of mass and how it turns are its
solid colliders', and with **Use Auto Mass** its mass is too, from the tick your code switches one.

It makes a collider a trigger, or solid, the same way (`Open`, above), and any code reads whether a collider is one,
and its friction and bounciness. A trigger is passed through and hears `OnTriggerEnter2D` and `OnTriggerExit2D`; made
solid, what is in it is pushed out. A touch goes on through the change as Unity's does: a box resting on a floor made
a trigger hears nothing then, falls, and hears `OnTriggerExit2D` when it is out of it; a trigger made solid around a
box hears no `OnCollisionEnter2D`, and pushes the box out. `collider.friction` and `bounciness` are the collider's
material's, else its body's, else Unity's default (0.4 and 0).

### A collider's material and offset

Your code gives a collider another material, and moves it on its body, the same way, any object's:

```csharp unity
public class Skater : SimulatedIdentity
{
    public PhysicsMaterial2D ice, rubber;

    public void Land(bool onIce)
    {
        var own = GetComponent<Collider2D>();
        own.sharedMaterial = onIce ? ice : new PhysicsMaterial2D { friction = 1 };
        own.offset = new Vector2(0, -0.25f);
    }
}
```

A `PhysicsMaterial2D` field holds the **Friction**, the **Bounciness** and how each combines of the material the Inspector gives it, Unity's
default (0.4 and 0) where it gives none (it is then `null`, as in Unity); `new PhysicsMaterial2D { friction = 0, bounciness = 1 }` makes one, and
`frictionCombine = PhysicsMaterialCombine2D.Minimum` says how it combines. A collider
given one meets others with it from the next step, mixed as above, and any code reads `collider.sharedMaterial` and
its `friction`, `bounciness`, `frictionCombine` and `bounceCombine`. `collider.sharedMaterial == ice` says whether it is that material, as Unity's compares two
objects: each `new` is a material of its own. `collider.sharedMaterial = null;` gives a collider its `Rigidbody2D`'s **Material**
again, or Unity's default where that has none. An offset moves the collider on its body from the next step, through its object's
scale and turn: what it touches and the body's center of mass follow, as in Unity, and its mass stays. As in Unity, a
material made with a friction or a bounciness that is not a number or is infinite keeps the new material's own (0.4
and 0), one below 0 is 0, and one over 100,000 is 100,000; Unity logs an error for the first, and the simulation logs
nothing. An offset that is not a number is 0, and one past a million either way a million.

| You write | Instead |
|---|---|
| `ice.friction = 0;`, a material's friction or bounciness set (PCS0533) | In Unity it changes every collider that has the material. Give the collider one made where it's set: `own.sharedMaterial = new PhysicsMaterial2D { friction = 0, bounciness = ice.bounciness };` |
| `ice = rubber;`, a material field set (PCS0533) | Keep the materials in fields the Inspector sets, and give the collider the one it needs |
| An offset or a size set inside an expression (PCS0533) | Set it on a line of its own: `own.offset += v;` |

### A collider's size

A `BoxCollider2D`'s `size` and `edgeRadius`, a `CircleCollider2D`'s `radius` and a `CapsuleCollider2D`'s `size` and
`direction` are read and set the same way, `+=` and `*=` too, on any object's. This one crouches, its feet where they were:

```csharp unity
public class Croucher2D : SimulatedIdentity
{
    public Vector2 standing = new Vector2(1, 2), crouching = new Vector2(1, 1);
    BoxCollider2D box;
    void Awake() { box = GetComponent<BoxCollider2D>(); } // kept: your object's own collider

    [Command, WithOwnership]
    public void Crouch(bool down)
    {
        Vector2 size = down ? crouching : standing;
        box.offset += new Vector2(0, (size.y - box.size.y) / 2);
        box.size = size;
    }
}
```

What it touches follows from the next step, at the object's scale. The body keeps its mass, unless it has **Use Auto
Mass**. Unity's own collider follows it with the runner's **Physics Mirror** on. A box thinner than about
1 cm meets nothing. Resize your object's own collider where you can: code that resizes one a field or a query names keeps
every collider of the game ready for it, at a small cost each tick.

A box with **Auto Tiling** is the whole sprite's in your code: its `size` isn't its one sprite's as in Unity, and a new
`offset` moves it by just the change. Unity's own collider doesn't follow that, even with **Physics Mirror** on. Turn Auto
Tiling off on a box your code resizes or moves.

A `PolygonCollider2D`'s or an `EdgeCollider2D`'s points are the Inspector's (PCS0510): give the object two colliders and turn one off.

### Pushes at a point

`rb.AddForceAtPosition(force, point)` pushes the body where Unity's 2D pushes it: as a push at its center would, and
turned by the push about its center of mass, over its inertia. `rb.GetPointVelocity(point)` is how fast a point that
turns with the body goes (`GetRelativePointVelocity` of a point in the body's own frame), and `rb.centerOfMass` (in
the body's frame) and `rb.worldCenterOfMass` are where its weight is centered:

```csharp unity
public class Lander2D : SimulatedIdentity
{
    public bool thrusting;

    [Simulate]
    void FixedUpdate()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        if (thrusting) // its left engine, half a meter left of its middle: it goes, and turns right
            rb.AddForceAtPosition(rb.GetRelativeVector(Vector2.up) * 20, rb.GetRelativePoint(new Vector2(-0.5f, 0)));
    }
}
```

- **The center of mass is the colliders'**, each weighed by its area, as Unity's 2D weighs them: a box with a circle
  two meters above it has its center 0.88 meters up. A Kinematic or Static body's center is its place.
- `ForceMode2D.Force` (the default) is a tick's push, `Impulse` all at once, as `AddForce` gives them.
- Each works of the object's own body and of another's (what a ray met, a field), as `AddForce` does. Code that reads
  a center or a point's speed reads the world the last physics step left, as a query does. A new object's center is known
  from its `Start` on.
- A body never asked pays nothing for it: nothing about its center is kept.

### A body's mass

`rb.mass` and `rb.inertia` are Unity's, read and set, from the tick the object is made:

```csharp unity
public class Hauler : SimulatedIdentity
{
    public bool pickedUp;
    public float crateMass = 2, thrust = 3;

    [Simulate]
    void FixedUpdate()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        if (pickedUp)
        {
            rb.mass += crateMass;   // heavier: the same push moves it less, from this tick's step
            pickedUp = false;
        }
        rb.AddForce(Vector2.right * thrust * rb.mass); // the same speed whatever it weighs
    }
}
```

- **`mass`** is the Inspector's **Mass**, or with **Use Auto Mass** what its colliders weigh (their area times their
  density), and 1 where they weigh nothing. A mass set is Unity's: one that isn't a number, or is infinite, changes
  nothing, and the rest is kept between 0.0001 and 1,000,000 (-3 is 0.0001). With Use Auto Mass on, a mass set changes
  nothing, as in Unity; set it off in the Inspector to set the mass from code.
- **`inertia`** is what the colliders make of the body's mass until code sets it; one set is kept, through a mass set
  and colliders that come and go, as Unity keeps it, and is set with the same limits. A Kinematic or Static body
  reads 0, one with **Freeze Rotation** 0 unless its inertia was set, and one with no solid collider 1.
- A mass or an inertia set is the body's in this tick's step: an impulse given after it is divided by the new mass.
- It is the match's, as a body's speed is: the same after a rollback, and on a player who joins later.
- Another object's body is read and set the same way (what touched, what a ray met, a field the Inspector fills),
  each change a line of its own.
- What it costs: an object whose class reads or sets its own body's mass or inertia keeps its mass/inertia state, and
  the physics is told of it only in a tick it changes. Where any code of your game reads or sets another object's,
  every `PurrRigidbody2D`'s object keeps one. A game that never names `mass` or `inertia` keeps none and asks nothing.
:::

:::godot godot-csharp
### What the match takes of Godot's 2D nodes

| In Godot | In the match |
|---|---|
| A script that extends `SimulatedRigidBody2D`, `SimulatedAnimatableBody2D`, `SimulatedCharacterBody2D`, `SimulatedArea2D` | A dynamic body, a kinematic one, a character (A character, below), a trigger |
| `RigidBody2D`, `AnimatableBody2D`, `StaticBody2D`, `CharacterBody2D` with no script or a plain one; a frozen `RigidBody2D` | Dynamic, kinematic, static, a character nothing moves; static or kinematic by its **Freeze Mode**: moved by its place, a kinematic one goes there over the step and pushes what is in its way. One that moves is shown by its node |
| `RectangleShape2D`, `CircleShape2D`, `CapsuleShape2D` | A box, a circle, a capsule |
| `ConvexPolygonShape2D`, `CollisionPolygon2D` in Solids mode | A polygon: a concave outline cut into convex pieces, each over 8 points a fan of polygons |
| `ConcavePolygonShape2D`, `SegmentShape2D`, `CollisionPolygon2D` in Segments mode | A segment each, the last back to the first for a polygon's outline |
| A second shape of a kind | One more part of the body |
| The node's scale and the shape's | In the points: a box's size by each axis, a circle's radius by the larger, a capsule's by x |
| A `StaticBody2D`, `AnimatableBody2D`, `Area2D` or `TileMapLayer` under a node that moves, turns or is scaled | It goes with it, as [in 3D](physics.md#a-body-under-a-node-that-moves). A `RigidBody2D` or a `CharacterBody2D` goes its own way |
| The body's **Mass** | Spread over its solid shapes by their area |
| **Linear** and **Angular Damp**, Combine or Replace | The project's default (0.1 and 1) plus the body's, or the body's |
| **Linear** and **Angular Velocity**, **Gravity Scale**, **Lock Rotation**, **Continuous CD**, **Can Sleep** off, **Sleeping** | What it starts at, the same scale, no turn, swept against every body, never sleeps, starts asleep |
| A `PhysicsMaterial`'s **Friction**, **Bounce**, **Rough** and **Absorbent** (with none, a friction of 1) | The same, on each shape. Two bodies mix them [as in 3D](physics.md#moving-platforms-and-pushing-crates), which is Godot's way |
| A `TileMapLayer` whose TileSet has a physics layer | A static body of that layer and mask. Where the TileSet has several, it's still one body, and each tile's shapes have the layer and mask of theirs. Tiles whose one polygon is the whole square are one surface, so nothing catches on the seams between tiles that lie flat; every other tile's polygons are their own, turned and flipped as the cell is. Simulated code can change the tiles ([Tilemaps](tilemaps.md)) |
| A `StaticBody2D`'s or `AnimatableBody2D`'s **Constant Linear** and **Constant Angular Velocity** | The same: a conveyor belt or a turntable, which stays where it is and carries bodies and characters ([Conveyor belts](physics.md#conveyor-belts)) |
| A tile's **Linear Velocity** in its TileSet | The same: what's on such tiles is carried along. A tile's **Angular Velocity** does nothing, and is said (PGD0092) |
| **One Way Collision**, on a shape or a tile's polygon | A one-way shape (One-way platforms, below) |
| **Collision Layer** and **Collision Mask** | The same, met by Godot's rule, as in [3D](physics.md) |

A rigid body's own code reads and sets `linear_velocity`, `angular_velocity`, `rotation` and its place, pushes it by
`apply_central_impulse`, `apply_impulse(j, at)`, `apply_central_force`, `apply_force(f, at)`, `apply_torque` and
`apply_torque_impulse` (a force lasts the tick's step, as Godot's), and sets its layers as in 3D. In C# they are
`LinearVelocity`, `ApplyCentralImpulse` and the others. Another node's rigid body is pushed the same way. `at` counts from
the body's origin along the world's axes, and the push turns the body about its center of mass, as in Godot.
Drive an animatable body by its position and rotation. Its motion during the physics step can push rigid bodies
and carry them by friction. A crate can slip as the platform accelerates or reverses. Let friction move the crate
instead of adding the platform's displacement to it each tick. The platform has no rigid body velocity or impulse members.

**Refused, each with what to do:** a `WorldBoundaryShape2D` (PGD0087: a floor as wide as the level does it), a
`SeparationRayShape2D`; a body's own center of mass (Custom) or inertia, a **Constant Force** or **Torque** (PGD0092); a force or impulse on another class,
or with arguments that aren't Godot's (PGD0094); `transform` or `scale` of a body, and a
character's `linear_velocity` (PGD0015); a joint of another class, a spring of no stiffness or between bodies none of
which moves, a pin's limit whose lower is above its upper (PGD0075); a joint whose Node A or B isn't a body (PGD0076); a 3D query or shape in a 2D game (PGD0077,
PGD0089); a game with 2D bodies and 3D ones (PGD0091; PGC0002 in C#).

**Left out, each with a warning** (PGD0092): an `Area2D`'s **Gravity** or **Damp Space Override**: keep what enters and leaves
a `SimulatedArea2D` in a list, and push each from its tick. A `PinJoint2D`'s **Softness**: a pin is stiff in the match, so use a `DampedSpringJoint2D` for a soft one.
Any other setting you changed that does nothing in the match, such as **Collision Priority** or a joint's **Bias**. A rigid body's **Custom Integrator**: gravity and damping still move it, so where its script does those, set its Gravity
Scale to 0 and both its Damp Modes to Replace. A body an `AnimationPlayer` moves stays where the scene has it: move it from
its own script's tick. A plain script, its own or that of a node it's under, doesn't move it either: make that script
simulated.
:::

:::godot-csharp
To drive a platform that has no script, declare `[Export] public AnimatableBody2D Deck;` on the
simulated controller and assign the platform in the Inspector. In a simulated method, use
`Deck.GlobalPosition += new Vector2(dx, 0f);` where `dx` is the horizontal distance in pixels
for this tick. To check the grip, compare how far the crate slips relative to the deck with
its usual friction and with zero friction.
:::

:::web
### Bodies and colliders on an entity

A `Physics2D.Body` has `type`, `position`, `angle` (radians), `velocity`, `spin`, `impulse` and `turn` (an angular
impulse) given in this tick's step, `gravityScale`, `linearDamping`, `angularDamping`, `fixedRotation`,
`lockPositionX` and `lockPositionY`, `bullet`, `asleep`, `sleepSpeed`, `paused` (out of the physics), `rewind`, and
`layer`, `mask` and `group`. Its colliders are `BoxCollider` (`size`, `offset`), `CircleCollider` (`radius`, `offset`),
`CapsuleCollider` (the middles of its two circles, `a` and `b`, and `radius`), `PolygonCollider` (convex `points`, a
rounding `radius`), `SegmentCollider` (`a`, `b`), `ChainCollider` (`points`, `loop`) and `TilemapCollider`, each with
`density`, `friction`, `bounce` and `trigger` (a segment, a chain and a tilemap have no density).

In a class on that entity, `this.position` and `this.rotation` are the body's. Set `this.position` to put the body there. A
method takes the body as a parameter, and can give it to another: `push(body: Physics2D.Body) { body.velocity = new Vec2(5, 0); }`.

`Physics2D.gravity`, `substeps`, `hitSpeed`, `bounceSpeed`, `sleeping` and `maxSpin` set the world, read and written in
simulated code. A body turns up to 45 degrees a tick unless `Physics2D.maxSpin` says how fast bodies may spin, in radians a
second: `Physics2D.maxSpin = 40;`. With a higher limit than 45 degrees a tick, they turn that far, up to 90. It's one limit
for all of them: a 2D body has none of its own.

`Physics2D.TilemapCollider` is a level of square tiles: cell `(col, row)` is `solid[row * columns + col]`, with its
lowest corner at `offset + (col, row) * tileSize`. The build merges the solid cells into a few shapes, however many there
are. On a static or kinematic body their surface is one outline, so nothing catches on the seams between tiles that lie
flat; a trigger's tiles, and a dynamic body's, are boxes side by side. All of them are one collider to your code: a query
gives the tilemap once, and a touch of it starts at its first tile and ends as the last lets go. Simulated code can change
its tiles ([Tilemaps](tilemaps.md)).
:::

## One-way platforms

A one-way platform lets a body jump up through it from below and stands it on top. One that stops inside it falls
back through. What a touch was let through is part of the match, so a rollback in the middle of a jump plays it again
the same, and the platform moves and turns with its body.

:::unity
A `PlatformEffector2D` makes the colliders on its object that are **Used By Effector** a one-way platform in the
simulation, as in Unity. Its settings:

| In the Inspector | In the simulation |
|---|---|
| **Surface Arc** | The directions, about the platform's up, from which a body stands on it |
| **Use One Way** | Off, the platform is solid from every side |
| **Rotational Offset** | Turns the platform's up counterclockwise, as Unity does: 90 is one-way from its left |
| **Use Side Friction**, **Use Side Bounce**, **Side Arc** | Each off, as in Unity's default, a body against the platform's sides within the Side Arc has no friction or bounce there, so it slides down a side rather than cling to it |
| **Use One Way Grouping** | While one of a body's colliders passes through the platform, all of them do, so a character of two colliders isn't held by one of them |
| **Use Collider Mask**, **Collider Mask** | The layers the platform meets, in place of the project's **Layer Collision Matrix**, as Unity has it: Everything meets a layer the matrix leaves out |

A collider beside the effector that isn't **Used By Effector** is solid from every side, in the simulation as in
Unity; the build says so of the object, in case it was meant one-way.

Your code turns it by its **Rotational Offset**, Unity's drop-through:

```csharp unity
public struct DropThrough : IEvent { }
public struct Held : IEvent { }

public class Ledge : SimulatedIdentity
{
    PlatformEffector2D effector;
    void Awake() { effector = GetComponent<PlatformEffector2D>(); }

    [On<DropThrough>] void Drop(DropThrough e) { effector.rotationalOffset = 180; } // what comes down on it falls through
    [On<Held>] void Hold(Held e) { effector.rotationalOffset = 0; }                 // one-way from below again
}
```

Read, `rotationalOffset` gives what the Inspector set or the code since; `+=` and the rest work. Turning it wakes and
resets contacts for bodies already resting on the platform so they fall through on the next step. Another
object's effector is set the same way, through a field (`public PlatformEffector2D ledge;`) or its `GetComponent`.
The build checks that each object of a class that sets its own has a PlatformEffector2D that's on, with a collider Used
By Effector.

Every other setting is read and set the same way, and takes hold from the next step:

```csharp unity
public class Gate : SimulatedIdentity
{
    public PlatformEffector2D ledge;

    public void Shut()
    {
        ledge.useOneWay = false;                          // solid from every side: what is in it is pushed out
        ledge.colliderMask &= ~LayerMask.GetMask("Ghost"); // ghosts fall through it
    }
}
```

They are `surfaceArc`, `sideArc`, `useOneWay`, `useOneWayGrouping`, `useSideFriction`, `useSideBounce`,
`useColliderMask`, `colliderMask` and `enabled`. As in Unity, a surface arc is held to 0 to 360, a side arc to 0 to 180
and an offset to a turn either way, and one that is not a number changes nothing.
:::

:::godot godot-csharp
Tick **One Way Collision** on a `CollisionShape2D`, a `CollisionPolygon2D` or a tile's polygon: the shape is solid
from its node's -Y (against its direction, as Godot 4.7 has it), and lets bodies through from below and from the
sides. A character's moves and the queries pass through one-way shapes as bodies do. **One Way Collision Margin** isn't
read: the match's physics holds a touch off in its own way.
:::

## Joints

:::unity
Each of the package's 2D joints (Add Component > PurrNet Cheetah > Purr Hinge Joint 2D and the others; adding one
adds a `PurrRigidbody2D`) joins its object's body to its **Connected Rigid Body**, another object's `PurrRigidbody2D`,
or, with none, to the world at its **Connected Anchor**, as Unity's 2D physics does: the same Box2D joints, between
the same two bodies, turning and sliding the same way round. A joint that is turned off joins nothing until your code
sets its `enabled`, as in Unity.
**Enable Collision** lets the two bodies meet; **Auto Configure Connected Anchor** and **Auto Configure Distance** are
worked out from where the scene has the objects, as Unity works them out when the game starts. A joint you add in the
Inspector has Auto Configure Connected Anchor on, where Unity's is added with it off. Unity's own 2D joints hold bodies
of Unity's own and aren't read: the right-click above makes a rig of them the package's.

| Joint | In the simulation |
|---|---|
| `PurrHingeJoint2D` | The body turns about its **Anchor**; **Use Limits** holds it within the **Lower** and **Upper Angle** as Unity measures them, from where it started; **Use Motor** turns it at the **Motor Speed** with at most the **Maximum Motor Force** |
| `PurrDistanceJoint2D` | The two anchors stay the **Distance** apart; with **Max Distance Only**, a rope, slack up to it |
| `PurrSpringJoint2D` | A spring of that **Distance**, its **Frequency** and **Damping Ratio**: a body hung from it sinks by its weight as in Unity. A Frequency of 0 holds the distance rigidly |
| `PurrFixedJoint2D` | The two bodies held as they started; with a **Frequency**, their turn softly and their place still held, as Unity's |
| `PurrSliderJoint2D` | The body slides along the **Angle**'s line, fixed in the joint's own body and turned with it (with **Auto Configure Angle**, the line between the two anchors), within the **Lower** and **Upper Translation** with **Use Limits**, driven by **Use Motor** |
| `PurrWheelJoint2D` | The connected body (the wheel) rides the **Suspension**'s line, fixed in the joint's own body (the chassis), on a spring of its **Frequency** and **Damping Ratio**, and **Use Motor** turns it |
| `PurrFrictionJoint2D` | The two bodies held back from moving and turning against each other by at most the **Max Force** and **Max Torque** |

Simulated code reaches all seven package 2D joints through `GetComponent<PurrHingeJoint2D>()` (and the others):
reading and setting `connectedBody`, `enabled`, `enableCollision`, `breakForce`, `breakTorque`, motors, limits,
suspension, distance, frequency, dampingRatio, maxForce/maxTorque, reading `reactionForce`, `reactionTorque`,
`jointAngle`, `jointSpeed`, `jointTranslation`, `jointLinearSpeed`, and destroying a joint with `Destroy(joint)`.
`AddComponent<Purr*Joint2D>()` and moving anchors or slider angle from code aren't carried yet.

For a horizontal rail, put the slider on the car and leave **Connected Body** empty to anchor it to the world.
In an editor script, before saving the scene, start with an unrotated `car` GameObject with a `PurrRigidbody2D`:

```csharp unity fragment
var rail = car.GetComponent<PurrSliderJoint2D>() ?? car.AddComponent<PurrSliderJoint2D>();
rail.autoConfigureAngle = false;
rail.angle = 0;
rail.autoConfigureConnectedAnchor = true;
rail.useLimits = true;
rail.limits = new JointTranslationLimits2D { min = -6, max = 6 };
```

`jointTranslation` measures the connected anchor from the car's anchor along the rail. Moving the car two units
right from its starting point reads −2. Moving it two units left reads +2. For a stop on the right, check
`rail.jointTranslation <= -6f + tolerance` in simulation. Choose a tolerance for the car's speed and the tick
rate. The solver can let the car travel a little past the stop, so an exact equality check can miss it.

For a tow rope, turn on **Max Distance Only** on a distance joint. A slack rope can move freely until it
reaches its limit. The joint reports `reactionForce` from the last physics substep. The break check uses
that same reading. A short pull from `AddForce` can move the load during an earlier substep and leave
very little tension by the last one. Tune `breakForce` at the tick rate and substep count you plan to ship.

```csharp unity
public class Crane : SimulatedIdentity
{
    PurrHingeJoint2D hinge;

    [On<Events.Spawned>] void OnSpawned() { hinge = GetComponent<PurrHingeJoint2D>(); }

    [Simulate]
    void Turn()
    {
        if (hinge != null && hinge.jointAngle > 45)
            Destroy(hinge);
    }
}
```

Unlike a `PurrRigidbody2D`, a 2D joint kept in a field is a reference to another entity of the match: give it the
field in `[On<Events.EarlySpawned>]`, `[On<Events.Spawned>]` or a `[Simulate]` method, as above, not in a plain
`Awake`.
:::

:::godot godot-csharp
Add Godot's 2D joints to your scene. Set Node A and Node B to bodies in that scene, or leave one empty to
anchor the other body to the world. The build reads the joints and their settings from the scene. To bring
in a joint during play, instantiate a packed scene with a simulated root containing the joint and its bodies. A joint goes with
the simulated node it's under: free that node, and what hung from it falls. One under a body it joins goes with that body
alone, and a `RigidBody2D` isn't freed with what it's under, except with the root of a scene your code made: free the body
itself. In a C# match with [`shards`](settings.md), a joint goes with no node. Other than that, simulated code can't add,
remove or retarget an individual joint on existing bodies.

| Joint | In the match |
|---|---|
| `PinJoint2D` | A hinge where the pin is, with its **Angular Limit** and **Motor** |
| `GrooveJoint2D` | Body B slides along the joint's y, from 0 to the **Length**, its anchor at the **Initial Offset** along it |
| `DampedSpringJoint2D` | A spring from the joint on A to **Length** along its y on B: its **Rest Length**, **Stiffness** and **Damping**, sprung as stiffly as Godot's for the bodies' masses |
:::

:::web
`Physics2D.distanceJoint`, `hingeJoint`, `sliderJoint`, `fixedJoint`, `wheelJoint` and `motorJoint` join two entities
in simulated code, and `Physics2D.ignoreCollision(a, b)` keeps two bodies from touching. Each takes `anchorA`,
`anchorB`, `angleA`, `angleB`, `collideConnected` and `enabled`, and its own limits, springs (`hertz`, `dampingRatio`)
and motor:

```ts web support file=parts.ts
import { defineEntity, Physics2D, Vec2 } from "@purrnet/cheetah";

export const Hub = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    circle: new Physics2D.CircleCollider({ radius: 0.2 }),
});

export const Arm = defineEntity({
    body: new Physics2D.Body(),
    box: new Physics2D.BoxCollider({ size: new Vec2(1.5, 0.3) }),
});
```

```ts web
import { Events, on, Physics2D, Simulated, Vec2 } from "@purrnet/cheetah";
import { Arm, Hub } from "./parts.js";

export class Windmill extends Simulated {
    @on(Events.Started) static build() {
        const hub = Hub.spawn({ position: new Vec2(6, 4) });
        const arm = Arm.spawn({ position: new Vec2(6.75, 4) });
        Physics2D.hingeJoint(hub, arm, {
            anchorB: new Vec2(-0.75, 0),
            enableMotor: true, motorSpeed: 2, maxMotorTorque: 50,
        });
    }
}
```
:::

## Queries

```csharp unity
public class Stomper2D : SimulatedIdentity
{
    public LayerMask ground; // set in the Inspector
    public bool grounded, stomped;

    [Simulate]
    void Look()
    {
        var hit = Physics2D.Raycast(transform.position, Vector2.down, 1.1f, ground);
        grounded = hit;
        if (hit && hit.collider.GetComponent<Jumper>() != null)
            stomped = true;
    }
}
```

```gdscript godot file=stomper_2d.gd
class_name Stomper2D
extends SimulatedRigidBody2D

var grounded := false
var stomped := false


#@simulate
func _look(_delta: float) -> void:
	var space := get_world_2d().direct_space_state
	var query := PhysicsRayQueryParameters2D.create(position, position + Vector2.DOWN * 110.0, 1)
	query.exclude = [self]
	var hit := space.intersect_ray(query)
	grounded = not hit.is_empty()
	if grounded and hit.collider is Jumper:
		stomped = true
```

```csharp godot-csharp file=Stomper2D.cs
public partial class Stomper2D : SimulatedRigidBody2D
{
    public bool Grounded;

    [Simulate]
    void Look()
    {
        var space = GetWorld2D().DirectSpaceState;
        // The ground is on layer 1, and this body isn't
        var query = PhysicsRayQueryParameters2D.Create(Position, Position + Vector2.Down * 110f, 1);
        var hit = space.IntersectRay(query);
        Grounded = hit.Count > 0;
    }
}
```

```ts web
import { after, Physics2D, simulate, Simulated, Stages, Vec2 } from "@purrnet/cheetah";

export class Stomper extends Simulated {
    grounded = false;

    @simulate @after(Stages.Physics) look(body: Physics2D.Body) {
        const from = body.position;
        const hit = Physics2D.raycast(from, from.add(new Vec2(0, -1.1)), { ignore: this, mask: 1 });
        this.grounded = hit !== null;
    }
}
```

:::unity
In a `[Simulate]` method, `Physics2D` asks the simulation's 2D physics.

**Taken, in every overload with a layer mask or none:** `Raycast`, `Linecast`, `CircleCast`, `BoxCast`,
`CapsuleCast` and their `All` forms; `OverlapPoint`, `OverlapCircle`, `OverlapBox`, `OverlapArea`, `OverlapCapsule`
and their `All` forms; `Physics2D.AllLayers`, `DefaultRaycastLayers`, `IgnoreRaycastLayer`; `Physics2D.gravity` and
`Physics2D.bounceThreshold`, read and set. A `RaycastHit2D` as a `bool` (`if (hit)`), and its `point`, `normal`,
`centroid`, `distance`, `fraction`, `transform` (the object of the body it hit) and `collider` (the object of the
collider it hit). A `Collider2D` a query gives is its object: `hit.collider.transform`, `hit.collider.gameObject`,
`hit.collider.GetComponent<Enemy>()` and `found == null` work as in Unity. An array a query gives has its `Length`,
its elements and `foreach`. A query with no layer mask asks Unity's default, every layer but Ignore Raycast.

Triggers are met by every query, and a ray or a cast that starts in a collider meets it there, at a `distance` of 0: a
ray's `normal` is against the way it goes and its `point` where it starts, a cast's `normal` is the way out of the
collider. That is Unity's with **Queries Hit Triggers** and **Queries Start In Colliders** on, their defaults. A project
that turned either off is told so when the game is built, where its simulated code asks.

A cast from where a body rests doesn't meet the floor under it, as in Unity: `rb.Cast(Vector2.right, hits, 5)` meets the
wall ahead, over a floor made of many colliders too, and `rb.Cast(Vector2.down, hits, 0.1f)` meets the floor. So does a
`Physics2D.BoxCast` of the body's own size from where the body is. A box from anywhere else meets what it touches where it
starts.

**Refused, PCS0533, each with what to write:**

| You wrote | Write instead |
|---|---|
| `RaycastNonAlloc` and the other `NonAlloc` forms | The form that gives an array, `var found = Physics2D.RaycastAll(...);` then `found.Length`: it is made in the tick's own memory, so it costs no garbage |
| A `ContactFilter2D` given to `Physics2D`'s query, or a list or array of results the code keeps (Unity 6's forms) | The single form or the `All` form, with the layers as an `int` mask |
| `minDepth` or `maxDepth` | Leave them out: the simulation's 2D bodies have no depth, and every query meets colliders at every depth |
| A `CapsuleDirection2D` kept in a variable or a field | Say it in the call: `CapsuleDirection2D.Vertical` |
| `Physics2D.queriesHitTriggers`, `queriesStartInColliders` | Nothing: they are on, as Unity's are by default. Put what a query should pass by on a layer its mask leaves out |
| `collider.density` | Set it in the Inspector: purr bakes it into the shape (`isTrigger`, `friction` and `bounciness` are the simulation's: "Turning a collider off, or making it a trigger"; `offset` and `sharedMaterial`: "A collider's material and offset"; its size: "A collider's size") |
| `collider.Overlap` from a place and an angle | `collider.Overlap(filter, results)`, of where it is ("Contact filters", below) |
| `collider.Cast` from a place and an angle | `Cast(direction, hits, distance, ignoreSiblingColliders)` from where it is, or with a filter ("Contact filters", below) |
| `Distance` with places and angles (of a collider somewhere else) | `Distance(collider)`, of where they are |
| `Physics2D.GetRayIntersection` and its forms | `Physics2D.OverlapPoint` of where the ray crosses z = 0 |
| `Physics2D.Simulate`, `SyncTransforms`, `autoSyncTransforms`, the solver settings | Nothing: the simulation steps its 2D physics every tick itself |

An operator or constant initializer that asks `Physics2D` is refused (PCS0521): ask in a method of your simulated
class; a query in a property is refused too.

**Plain C# asks Unity's 2D physics, not the simulation's.** `Physics2D.Raycast` in `Update` or a button's method is
Unity's own. It meets the level's colliders (scenery), and a simulated body's where the runner's **Physics Mirror** is
When Asked ([What Unity sees of the simulation's objects](#what-unity-sees-of-the-simulations-objects), below). Use it
for what only shows (aiming a cursor, a hover outline). What decides the game asks in a `[Simulate]` method.

### Touches

The ground check of every platformer tutorial is the simulation's: `IsTouching`, `IsTouchingLayers` and `GetContacts`
of a `PurrRigidbody2D`, a `Collider2D` and `Physics2D` answer as Unity's 2D does, of the world the last physics step
left:

```csharp unity
public class Platformer : SimulatedIdentity
{
    public int groundLayers;   // an int mask: 1 << LayerMask.NameToLayer("Ground"), set in the Inspector
    public float jumpSpeed = 6;
    public bool jump, grounded;

    [Simulate]
    void FixedUpdate()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        grounded = rb.IsTouchingLayers(groundLayers);
        if (jump && grounded)
            rb.AddForce(Vector2.up * jumpSpeed, ForceMode2D.Impulse);
    }
}
```

- **A trigger counts**, from both sides: a collider in a trigger touches it, and the trigger touches the collider, by
  the other's layer (a trigger on the Water layer makes what's in it `IsTouchingLayers` of Water).
- **`GetContacts` of `ContactPoint2D`s** gives where solids touch (a trigger's touch has no points): each point's
  `collider` is the other's, `otherCollider` yours, and its `normal` points into yours. **Of `Collider2D`s**, it gives
  each collider touching once, triggers included.
- An array is filled up to its length, and a `List` cleared and filled with all of them; each gives how many it wrote.
  Make the array or the list in the method, or keep it in a field: it is yours, filled where you call.
- A body's questions take all its colliders; a collider's its own shapes. `Physics2D.IsTouching(a, b)` is
  `a.IsTouching(b)`.
- Nothing is kept for them: a game that never asks pays nothing.

### Points and distances

`OverlapPoint`, `ClosestPoint` and `Distance` of a `PurrRigidbody2D`, a `Collider2D` and `Physics2D` answer as Unity's
2D does, of the world the last physics step left:

```csharp unity
public class Reacher : SimulatedIdentity
{
    public Collider2D ground;   // the Inspector's, or one a query found
    public Vector2 target;
    public bool nearGround, reached;

    [Simulate]
    void FixedUpdate()
    {
        var feet = GetComponent<Collider2D>();
        var gap = feet.Distance(ground);
        nearGround = gap.isValid && gap.distance < 0.1f;
        if (feet.OverlapPoint(target)) reached = true;
    }
}
```

- **`OverlapPoint`** has no skin: a point on the edge is in, one 5 mm out isn't.
- **A disabled collider** is skipped, as in Unity.
- **`ClosestPoint`** gives the point of the collider (or of the body's colliders, the nearest) nearest the point, or
  the point itself where it's inside. **`Distance`** gives a `ColliderDistance2D`: `distance` between the nearest
  points, less than nothing by how deep they overlap (`isOverlapped`), `pointA` on the first and `pointB` on the
  second, `normal` from pointB to pointA. Both measure a box, a polygon or an edge with Unity's skin of 0.01 (its
  Default Contact Offset), a circle with none, as Unity's do: two boxes 2 apart are 1.98.
- A body's questions take all its colliders; a collider's its own shapes. `Physics2D.ClosestPoint(point, collider)`
  is `collider.ClosestPoint(point)`, `Physics2D.Distance(a, b)` is `a.Distance(b)`.
- A `ColliderDistance2D` is what the physics found: keep a value of your own to change. Nothing is kept for these: a
  game that never asks pays nothing.

### Casts of a collider

`Cast` of a `Collider2D` and a `PurrRigidbody2D`, and `Raycast` of a `Collider2D`, answer as Unity's 2D does, of the
world the last physics step left:

```csharp unity
public class Feeler : SimulatedIdentity
{
    public int groundLayers;
    public Vector2 facing = Vector2.right, wallAt;
    public bool landing;
    RaycastHit2D[] hits = new RaycastHit2D[4];

    [Simulate]
    void FixedUpdate()
    {
        var feet = GetComponent<Collider2D>();
        landing = feet.Cast(Vector2.down, hits, 0.1f) > 0; // what the feet would meet going 10 cm down
        int ahead = feet.Raycast(facing, hits, 2, groundLayers); // a ray from the feet's middle
        if (ahead > 0) wallAt = hits[0].point;
    }
}
```

- **`Cast`** moves the collider's shapes (a body's: all its colliders') from where they are and gives what they meet,
  nearest first. It meets every layer and triggers, and a collider's passes over the other colliders of its body
  unless `ignoreSiblingColliders` is false. A hit is 5 mm short of a face, as Unity's is; its `point` is the middle of
  where the faces meet, its `centroid` the body's place moved along to it.
- **`Raycast`** of a collider starts at the middle of its bounds and passes over that collider alone; its layers are
  all unless `layerMask` says.
- An array is filled up to its length, a list made what was found; each gives how many. `fraction` is the distance's
  share of the one asked, or with none (`Mathf.Infinity`) the distance itself, as Unity's.
- Nothing is kept for these: a game that never asks pays nothing.

### Contact filters

A `ContactFilter2D` chooses what a touch or a cast keeps, as the ground check and the kinematic controller of Unity's
tutorials use one:

```csharp unity
public class Mover2D : SimulatedIdentity
{
    public ContactFilter2D ground;   // the Inspector's: Use Normal Angle, 45 to 135, so only what is underneath
    public bool grounded;
    public int count;
    ContactFilter2D movement;
    RaycastHit2D[] hits = new RaycastHit2D[16];

    [Simulate]
    void FixedUpdate()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        grounded = rb.IsTouching(ground);
        movement.useTriggers = false;
        movement.SetLayerMask(Physics2D.GetLayerCollisionMask(gameObject.layer));
        count = rb.Cast(Vector2.down, movement, hits, 0.1f);
    }
}
```

- **Taken:** `new ContactFilter2D()`, with its parts by name (`new ContactFilter2D { useTriggers = true }`), a field
  the Inspector sets, `ContactFilter2D.noFilter`; `useTriggers`, `useLayerMask`, `layerMask`, `useNormalAngle`,
  `useOutsideNormalAngle`, `minNormalAngle`, `maxNormalAngle`, `SetLayerMask`, `ClearLayerMask`, `SetNormalAngle`,
  `ClearNormalAngle`, `NoFilter`, `isFiltering` and `IsFilteringNormalAngle`. A filter is given to `IsTouching`
  (with another collider or none), `GetContacts` (of points or of colliders), `Overlap` and `Cast` of a body or a
  collider, `Raycast` of a collider, and `Physics2D.IsTouching`, `GetContacts` and `OverlapCollider`.
- **`Overlap`** of a collider or a body (`OverlapCollider` before Unity 6), with a filter or none, gives the colliders
  it overlaps or touches where it is, into your array or list, and how many: a box's, a polygon's and an edge's
  outline count 0.01 out (Unity's Default Contact Offset), a circle's and a capsule's none, as Unity's; its own body's
  colliders never. A filter keeps the others' triggers and layers, and asks no normal, as Unity's doesn't.
- **What it keeps is Unity's:** `new ContactFilter2D()` leaves triggers out, `NoFilter()` keeps everything;
  `useLayerMask` keeps the layers of `layerMask`; `useNormalAngle` keeps a touch with a point whose normal is in the
  range (degrees, counter-clockwise from right), a trigger's touch whatever the range (it has no points), and a cast's
  hits by their normals; `useOutsideNormalAngle` keeps the rest instead. `SetNormalAngle` puts the range in 0 to 360
  as Unity's does.
- **Refused, PCS0533:** a filter's depth (`useDepth`, `minDepth`, `maxDepth`, `SetDepth`, `IsFilteringDepth`): leave
  it out, the 2D bodies have no z; `IsFilteringTrigger` and `IsFilteringLayerMask`: write what each says
  (`!filter.useTriggers && collider.isTrigger`); `filter.NoFilter()` used as a value: write it on a line of its own,
  or `new ContactFilter2D().NoFilter()`; `Physics2D`'s queries with a filter: the plain form with a layer mask
  ("Queries", above).
:::

:::godot godot-csharp
Rays and shape queries are 3D's ([Queries](physics.md)) with 2D's names: `get_world_2d().direct_space_state`,
`PhysicsRayQueryParameters2D`, `PhysicsShapeQueryParameters2D` with a `CircleShape2D`, `RectangleShape2D` or
`CapsuleShape2D` made in the function, and a `transform` of `global_transform` or `Transform2D(angle, at)` (in C#
`GetWorld2D().DirectSpaceState`, `IntersectRay`, `IntersectShape`), and `cast_motion` (`CastMotion`) with a `motion` set. A shape made with no size has Godot's: a circle of
radius 10, a rectangle 20 by 20, a capsule of radius 10 and height 30. A ray passes by what it
starts in, unless you set `hit_from_inside = true` (`HitFromInside`): then it meets that where it starts, with a normal of zero.

A `RayCast2D` node under your object works as [a `RayCast3D` does](physics.md#a-raycast3d-node). It passes by the body it's
right under and what it starts in, unless you turn `exclude_parent` off or `hit_from_inside` on.

`test_move(from, motion)` and `move_and_collide(motion, true)` (`TestMove`, `MoveAndCollide(motion, testOnly: true)`
in C#) say what a `SimulatedRigidBody2D` or `SimulatedCharacterBody2D` would meet, and move nothing
([What a body would meet](physics.md#what-a-body-would-meet)).
:::

:::web
`Physics2D.raycast`, `raycastAll`, `cast`, `castAll`, `overlap` and `inside` are 3D's, with `Vec2`s; a cast's options
add its `angle` and `skin`, and an overlap's its `angle`. `raycastAll` and `castAll` give each collider once, where it's
met first, a `ChainCollider` or a `TilemapCollider` too. `Physics2D.overlapPoint(at)` gives every entity whose body
holds the point. `Physics2D.sweep(body, way)` and `sweepAll` say what a body would meet going along `way`
([What a body would meet](physics.md#what-a-body-would-meet)); their options are 3D's, with an `angle` for the rotation.
:::

## Layers

:::unity
Each 2D collider is on its object's **Layer**, and meets what Physics 2D's **Layer Collision Matrix** (Project Settings
> Physics 2D) has its layer meet, as in Unity: purr reads both when it builds the game, and warns if it can't read one of
the settings files. A collider on Default, where Default meets every layer, is baked as before, so a project that
doesn't use layers costs nothing for them. In simulated code a layer is its number and a mask its bits, as in 3D ([Layers](physics.md)): `LayerMask` fields and
`mask.value`, `LayerMask.NameToLayer` and `GetMask` of names said in the call, `gameObject.layer` read and set
(`hit.collider.gameObject.layer`), and `Physics2D.GetIgnoreLayerCollision(a, b)` and
`Physics2D.GetLayerCollisionMask(layer)`, which read the project's Physics 2D matrix (not 3D's), or the game's own
where its code changes it (The matrix changed from code, below).

### Colliders that never touch

`Physics2D.IgnoreCollision(a, b)` in a `[Simulate]` method (or a method it calls) makes two colliders pass through
each other from this tick's physics step, sensors too; `IgnoreCollision(a, b, false)` makes them meet again, and
`Physics2D.GetIgnoreCollision(a, b)` asks, either way round:

```csharp unity
public class Dropper : SimulatedIdentity
{
    public bool dropping;

    [Simulate]
    void FixedUpdate()
    {
        if (dropping) // through the platform under it, and onto the next
        {
            var platform = Physics2D.OverlapPoint((Vector2)transform.position + Vector2.down);
            if (platform != null)
                Physics2D.IgnoreCollision(GetComponent<Collider2D>(), platform);
        }
    }
}
```

- Two colliders resting on each other part in that tick's step, each hearing `OnCollisionExit2D` once, and a sleeping
  body wakes, as in Unity; said to meet again while they overlap, they touch in the next step and are pushed apart.
- **A pair is of two objects' colliders, all of them.** A collider in the simulation's code is its object's: an object
  with a box and a circle ignores both with the other's, where Unity ignores the one you named. Put the collider you
  mean on a child object of its own (with no `PurrRigidbody2D`) to ignore it alone: `collision.collider`,
  `hit.collider` and the child's own `GetComponent<Collider2D>()` are that child's.
- Queries still meet an ignored collider, as Unity's do.
- The pairs are the match's: a snapshot, a rollback and a player who joins late all have them. A pair whose collider
  is destroyed goes.
- A game that never calls these pays nothing for them.

### The matrix changed from code

`Physics2D.IgnoreLayerCollision(a, b)` in a `[Simulate]` method (or a method it calls) sets two layers apart in
Physics 2D's Layer Collision Matrix from this tick's physics step, `IgnoreLayerCollision(a, b, false)` sets them to
meet again, and `Physics2D.SetLayerCollisionMask(layer, mask)` sets a layer's whole row. `GetIgnoreLayerCollision` and
`GetLayerCollisionMask` read the matrix as the code has left it:

```csharp unity
public class PowerUp : SimulatedIdentity
{
    public bool ghost, wasGhost;

    [Simulate]
    void FixedUpdate()
    {
        if (ghost != wasGhost) // a power-up: walk through walls, but not the floor
        {
            Physics2D.IgnoreLayerCollision(LayerMask.NameToLayer("Player"), LayerMask.NameToLayer("Walls"), ghost);
            wasGhost = ghost;
        }
    }
}
```

- The matrix starts as your project's (Project Settings > Physics 2D), and is the same both ways round, as Unity's
  is: `SetLayerCollisionMask(8, mask)` sets layer 8's bit in every other layer's row as `mask` has that layer.
- Two colliders resting on each other part in that tick's step and a sleeping body wakes, as in Unity. **Layers set
  to meet again while their colliders overlap touch in the next step**, and are pushed apart: Unity's 2D touches a
  step later.
- A layer outside 0 to 31 is an error where it's a number in the call, as Unity's throws; worked out as the game runs,
  it changes nothing.
- The matrix is the match's: a snapshot, a rollback and a player who joins late all have it.
- A method that reads the matrix of a game whose code changes it must be a method: a property or an operator that
  reads it is refused (PCS0521). With your code in several assemblies, read and change it in the same one: purr says
  so when it builds the game.
- **What it costs.** A game whose code changes the matrix has every 2D collider ask it of each pair it may make, and
  a row changed has the colliders on its layer asked again. A game that never calls these has none of that, and reads
  the project's matrix as constants.
:::

:::godot godot-csharp
A 2D body's **Collision Layer** and **Collision Mask** are read and set as in [3D](physics.md): `collision_layer`,
`collision_mask`, `set_collision_layer_value` and `set_collision_mask_value` (in C# `CollisionLayer` and the others).

One `CollisionShape2D` or `CollisionPolygon2D` goes off and on by its `disabled`, as in 3D
([A collider turned off](physics.md)), and a shape is resized and moved by its `shape.size`, `shape.radius` and
`position` ([A collider's size](physics.md)).
:::

:::godot-csharp
For one-sided contacts with runtime layer changes, see the [Area query limits](physics.md#layers).
:::

:::web
A body's `layer`, `mask` and `group` are 3D's ([Layers](physics.md)), and so is a collider's `enabled`, which turns that
one collider off and on as the match runs ([A collider turned off](physics.md)). Its `size`, `radius` and `offset`, a
capsule's or a segment's `a` and `b`, and a polygon's `points` are set as it runs too ([A collider's size](physics.md)). A `TilemapCollider`'s turns
all of its tiles off and on at once. `Physics2D.ignoreCollision(a, b)` keeps two
bodies from touching (Joints, above).
:::

## Touches

```csharp unity
public class Collector : SimulatedIdentity
{
    public int coins, health = 100;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        if (other.CompareTag("Coin"))
            coins += 1;
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        if (collision.relativeVelocity.magnitude > 8)
            health -= 10;
    }
}
```

```gdscript godot file=pickup.gd
class_name Pickup
extends SimulatedArea2D

var taken := false


#@on(body_entered)
func _entered(body: Node2D) -> void:
	if body is Jumper and not taken:
		taken = true
		queue_free()
```

```csharp godot-csharp file=Pickup.cs
public partial class Pickup : SimulatedArea2D
{
    public bool Taken;

    [On<Events.Touched2D>]
    void OnTouched(Events.Touched2D t)
    {
        if (Taken) return;
        if (t.Other is Jumper)
        {
            Taken = true;
            QueueFree();
        }
    }
}
```

```ts web
import { on, Physics2D, Simulated, type i32 } from "@purrnet/cheetah";

export class Collector extends Simulated {
    coins: i32 = 0;
    health: i32 = 100;

    @on(Physics2D.Touched) touched(e: Physics2D.Touched) {
        if (e.trigger) this.coins += 1;
    }

    @on(Physics2D.Hit) hit(e: Physics2D.Hit) {
        if (e.speed > 8) this.health -= 10;
    }
}
```

:::unity
### Collision and trigger messages

Mark `OnCollisionEnter2D`, `OnCollisionStay2D`, `OnTriggerEnter2D` and `OnTriggerStay2D` with
`[On<Events.Touched2D>]`, and `OnCollisionExit2D` and `OnTriggerExit2D` with `[On<Events.Parted2D>]`, and the
simulation sends them, on every machine, as its 2D physics finds two colliders touching, staying in touch, or no
longer touching (above).

Unity's own 2D physics doesn't move a simulated object, and sends a touch only of what it moves itself: an unmarked
one never runs for the match's touches. The build warns of it (PCS0909), and the quick fix adds the mark. What only
shows the touch (a sound, a spark) is marked `[On<Events.Touched2D>, Local]` (or `[On<Events.Parted2D>, Local]`): it
runs on this machine as its simulation sees the touch, changes nothing of the match, and reads its own object alone
(what the touch was, how hard and against what, is kept in a field by the simulated handler).

As in Unity, a collision message goes to both bodies' objects and a trigger message to the trigger's and to the
object of what came in; each is sent once for each pair of colliders, so a body of two colliders on the floor hears
`OnCollisionEnter2D` twice. A collider of several shapes (a `PolygonCollider2D` that isn't convex, an `EdgeCollider2D` of
several segments, a tilemap's, a composite) is one collider: Enter comes as the first of its shapes is touched and Exit
as the last lets go, one Stay a step between them, and a `Collision2D` has the contacts of them all.

A script on a child of a `PurrRigidbody2D`'s object that has a collider of the body's (feet, a hitbox) hears that
collider's messages too, collisions and triggers, as in Unity: its `collision.otherCollider` is that collider, and
`relativeVelocity` and the contacts are its body's.

**Taken:** a trigger message's `Collider2D` is the object of the collider that came in, as a query's is
(`other.GetComponent<Wallet>()`, `other.CompareTag("Player")`, `other.transform.position`). A `Collision2D`'s
`gameObject` and `transform` (the other body's object), `collider` (the other's collider: Unity 2D names it so) and
`otherCollider` (this object's own), `relativeVelocity`, `contacts`, `contactCount`, `GetContact(i)` and `enabled`
(always true: a touch a one-way platform lets through isn't sent); a `ContactPoint2D`'s `point`, `normal`,
`separation`, `normalImpulse`, `collider`, `otherCollider` and `enabled`. A `Collision2D` can be handed to a method of
your own, as any value.

**Refused, each with what to write:**

| You wrote | Write instead |
|---|---|
| `OnCollisionStay2D` or `OnTriggerStay2D` marked `, Local` (PCS0519) | Keep the state in a field from the simulated Stay handler and show it in a `[View]` method |
| A message handed something other than Unity's (PCS0519) | `OnCollisionEnter2D(Collision2D collision)`, `OnTriggerEnter2D(Collider2D other)` |
| `collision.rigidbody`, a contact's `rigidbody` (PCS0533) | `collision.gameObject.GetComponent<PurrRigidbody2D>()`; `contact.collider.GetComponentInParent<PurrRigidbody2D>()`: Unity's own `Rigidbody2D` is no body of the match |
| `collision.otherRigidbody` (PCS0533) | `GetComponent<PurrRigidbody2D>()` |
| `collision.GetContacts(array)` (PCS0533) | `collision.contacts`, or `collision.GetContact(i)` up to `collision.contactCount` |
| A contact's `tangentImpulse`, `relativeVelocity`, `friction`, `bounciness`, `otherRigidbody` (PCS0533) | `normalImpulse`; `collision.relativeVelocity`; the colliders' own, set in the Inspector; `GetComponent<PurrRigidbody2D>()` |
| `new Collision2D()` (PCS0533) | Nothing: a message is handed the touch its physics found |
| `relativeVelocity`, the contacts, or another object's components, tag or place in an `[On<Events.Touched2D>, Local]` method (PCS0533) | Read them in the simulated handler and keep what is shown in a field, which a `[View]` method shows: a local handler runs at this machine's frame, when the physics and the match have gone on, and is handed its own object alone |

### The touch as the simulation's event

As in 3D ([Touches](physics.md)), the same touches are events of the simulation's own, with Unity's 2D suffix:
`Events.Touched2D`, `Events.Parted2D` and `Events.Hit2D`.

```csharp unity
public class Spiky : SimulatedIdentity
{
    public int coins, health = 100;

    [On<Events.Touched2D>]
    void OnTouched2D(Events.Touched2D t)
    {
        if (t.trigger) { coins += 1; return; }
        if (t.other.CompareTag("Spikes")) health -= 10; // t.other: the GameObject touched
    }
}
```

`t.collider` is the other's `Collider2D` and `t.thisCollider` yours (what a `Collision2D` calls `otherCollider`), the
same words as 3D's. A `ContactPoint2D` in `t.contacts` keeps Unity 2D's own names. `Events.Hit2D` has `other`,
`collider`, `thisCollider`, `point`, `normal` and `speed`.

An `[On<Events.Touched2D>, Local]` method is plain C# with Unity's own objects, as in 3D. Its `t.other` and colliders
are null where this machine shows none or can't say which collider.
:::

:::godot
A `SimulatedRigidBody2D` or `SimulatedArea2D` hears `body_entered(body)` and `body_exited(body)` by `#@on(body_entered)`
and `#@on(body_exited)`, as in 3D: once for each other body, however many shapes the two have. An `Area2D` with no
script is in the match only where a simulated field is set to it. Its **Monitoring** works as in 3D, and **Monitorable**
does nothing, as no area hears another.
:::

:::godot-csharp
A body or an area hears `[On<Events.Touched2D>]` and `[On<Events.Parted2D>]`: `t.Other` is the node it touched (a
`Node2D`), `t.Trigger` whether an area's. Each comes once for each other node, however many shapes the two have, as in
3D. `[On<Events.Hit2D>]` is for two bodies that meet faster than 100 pixels a second, as in 3D: `h.Other`, `h.Point`,
`h.Speed`, and `h.Normal`, which in 2D is the way from this body to the other. An `Area2D` with no script is in the
match only where a simulated field is set to it. Its **Monitoring** works as in 3D, and **Monitorable** does nothing, as
no area hears another.
:::

:::web
`@on(Physics2D.Touched)` and `@on(Physics2D.Parted)` give `other`, `part`, `otherPart` and `trigger`, and
`@on(Physics2D.Hit)` gives `other`, `part`, `otherPart`, `point`, `normal` and `speed`, as in 3D. They come once for
each pair of colliders. A `ChainCollider` or a `TilemapCollider` is one collider, whichever of its segments or tiles is
touched.
:::

:::godot godot-csharp
## A character

Extend `SimulatedCharacterBody2D`, set `velocity` and call `move_and_slide()`, as Godot's platformer template does:

```gdscript godot file=platformer.gd
class_name Platformer
extends SimulatedCharacterBody2D


#@simulate
func _move(delta: float) -> void:
	if not is_on_floor():
		velocity += get_gravity() * delta
	if Input.is_action_just_pressed("ui_accept") and is_on_floor():
		velocity.y = -400.0
	velocity.x = Input.get_axis("ui_left", "ui_right") * 300.0
	move_and_slide()
```

```csharp godot-csharp file=Walker2D.cs
public partial class Walker2D : SimulatedCharacterBody2D
{
    public float Speed = 300f;
    public bool OnGround;

    [Simulate]
    void Step()
    {
        var vel = Velocity;
        if (!IsOnFloor()) vel += GetGravity() * Match.DeltaTime;
        vel.X = Speed;
        Velocity = vel;
        MoveAndSlide();
        OnGround = IsOnFloor();
    }
}
```

It moves as a 3D character does ([A character](physics.md)): its one rectangle, circle or capsule is cast along
`velocity * delta` and slid along what it met, up to **Max Slides** times; a floor, a wall or a ceiling by **Floor Max
Angle** against **Up Direction**; put back down within **Floor Snap Length**; carried by what it stands on, and keeping
that speed as it jumps off (`get_platform_velocity()`), or not, by **Platform On Leave**. `get_gravity()` is the project's 2D gravity, whatever an area
sets. `is_on_floor()`, `is_on_wall()`, `is_on_ceiling()` and their `_only` forms, `get_floor_normal()`,
`get_wall_normal()`, `get_slide_collision_count()`, `get_slide_collision(i)`,
`get_last_slide_collision()` (a `KinematicCollision2D`), `get_real_velocity()`, `get_last_motion()` and
`move_and_collide(motion)` work as in Godot, `move_and_collide(motion, true)` and `test_move(from, motion)` try a move
without making it, and so does **Floating** motion mode. As in Godot, it doesn't push the bodies it walks into: give what
it slid into an impulse, as [in 3D](physics.md#moving-platforms-and-pushing-crates).

A collision's `get_collider_velocity`, `get_depth`, shapes and ids, and `move_and_collide`'s margin and recovery, are
refused (PGD0093), as are `move_and_slide()` and the others on another class, and a character whose shape isn't one
rectangle, circle or capsule. **Constant Speed**, **Block On Wall**, **Slide On Ceiling**, **Wall Min Slide Angle** (but in
Floating) and the platforms' **Floor** and **Wall Layers** do nothing in the match; the build warns where one isn't Godot's
default (PGD0092).
:::

:::unity
## A character

Add a **Purr Character Controller 2D** to an object with a Collider2D. Set its Purr Rigidbody 2D's **Body Type** to
Kinematic, and call `SimpleMove` each tick with how fast it runs along the ground:

```csharp unity file=Runner2D.cs
public class Runner2D : SimulatedIdentity
{
    public float topSpeed = 14, acceleration = 20, jump = 8;

    [Simulate]
    void Run(PurrCharacterController2D controller)
    {
        float wanted = Input.GetAxisRaw("Horizontal") * topSpeed;
        float speed = Mathf.MoveTowards(controller.groundSpeed, wanted, acceleration * Match.deltaTime);
        if (Input.GetButtonDown("Jump") && controller.isGrounded)
            controller.velocity += controller.groundNormal * jump;
        controller.SimpleMove(speed);
    }
}
```

It follows slopes and stops at walls. Run fast enough and it goes up walls and around loops. Off the ground it falls, and
`SimpleMove` steers it left and right. A tick that doesn't call `SimpleMove` leaves it where it is.

| Setting | What it does |
|---|---|
| **Slope Limit** | The steepest ground it stands on, and the sharpest corner it runs over. A sharper one sends it into the air |
| **Stick Speed** | How fast it has to run to stay on steeper ground, like a loop. Slower, it falls off |
| **Gravity Scale** | How much gravity pulls it in the air |
| **Layer Mask** | The layers it walks on and is stopped by |

Code reads and sets each of them, and `velocity`. `isGrounded`, `groundNormal` and `groundSpeed` say how the last tick left
it. Its object turns with the ground. To keep it upright, turn on **Freeze Rotation** on its Purr Rigidbody 2D.

A loop crosses itself, so put its two halves on two layers and switch **Layer Mask** at the top, with a trigger there. Let the halves overlap a little at the top:

```csharp unity file=LoopTop.cs
public class LoopTop : SimulatedIdentity
{
    public LayerMask leaving;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        if (other.TryGetComponent(out PurrCharacterController2D controller))
            controller.layerMask = leaving;
    }
}
```

It doesn't push the bodies it runs into, and a moving platform doesn't carry it.
:::

## Hitting what a player saw

As in [3D](physics.md): keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw
it. Bodies with no history stay solid, so a shot can't pass through walls.

```csharp unity
[assembly: Settings(maxRewind = 0.5f)]

public class Gunner : SimulatedIdentity
{
    public bool hitAny;

    [Simulate]
    void Fire()
    {
        if (!Input.GetKeyDown(KeyCode.F)) return;
        if (!PurrPhysics2D.Rewind(out var world)) return;     // too long ago
        var hit = world.Raycast(transform.position, Vector2.right, 50f);
        hitAny = hit;
    }
}
```

```gdscript godot file=gunner.gd
class_name Gunner
extends SimulatedRigidBody2D

var hit_x := 0.0


#@simulate
func _fire(_delta: float) -> void:
	var space := Simulated.rewind_2d()
	if space == null:
		return                                  # too long ago, or Max Rewind is 0
	var ray := PhysicsRayQueryParameters2D.create(position, position + Vector2.RIGHT * 5000.0)
	ray.exclude = [self]
	var shot := space.intersect_ray(ray)
	if shot:
		hit_x = shot.position.x
```

```csharp godot-csharp file=Gunner.cs
[assembly: Settings(maxRewind = 0.5f)]

public partial class Gunner : SimulatedRigidBody2D
{
    public bool HitAny;

    [Simulate]
    void Fire()
    {
        var space = Simulated.Rewind2D();
        // What it can hit is on layer 1, and this body isn't
        var ray = PhysicsRayQueryParameters2D.Create(Position, Position + Vector2.Right * 5000f, 1);
        var shot = space.IntersectRay(ray);
        HitAny = shot.Count > 0;
    }
}
```

```ts web
import { after, Physics2D, simulate, Simulated, Stages, Vec2 } from "@purrnet/cheetah";

export class Gunner extends Simulated {
    hitAny = false;

    @simulate @after(Stages.Physics) fire(body: Physics2D.Body) {
        const from = body.position;
        const shot = Physics2D.raycast(from, from.add(new Vec2(50, 0)), { ignore: this, rewind: true });
        this.hitAny = shot !== null;
    }
}
```

:::unity
Tick **Rewind** on each `PurrRigidbody2D` that can be shot (or set `rb.rewind = true` in simulated code). Inside an
owned object's `[Simulate]` or `[Command]` method, `PurrPhysics2D.Rewind(out var world)` takes the owning player's view
time, and `PurrPhysics2D.Rewind(time, out var world)` one your input carries. The rewound `world` asks `Raycast`,
`Linecast`, `CircleCast`, `BoxCast`, `CapsuleCast` and their `All` forms, and `OverlapPoint`, `OverlapCircle`,
`OverlapBox` and their `All` forms, as `Physics2D` does.
:::

:::godot
Set **Project Settings > Cheetah > Max Rewind**, and tick **Rewind** in the Inspector of each
`SimulatedRigidBody2D`, `SimulatedAnimatableBody2D` or `SimulatedCharacterBody2D` that can be shot (or set
`rewind = true` in its code). `Simulated.rewind_2d()` is `null` where the view time is too long ago.
:::

:::godot-csharp
Tick **Rewind** in the Inspector of each body that can be shot (or set `Rewind = true` in its code).
`Simulated.Rewind2D()` gives a space that casts at the owner's view time; where that is too long ago, it meets nothing.
:::

:::web
`purr({ maxRewind: 0.5 })` in your Vite config; give each body that can be shot `rewind: true`, and pass `rewind:
true` to the query.
:::

:::unity
## Where it behaves differently from Unity

- **Two triggers never touch.** Unity's 2D says a trigger in another touches it (`IsTouching`); the simulation's
  triggers see only solid colliders, as Box2D's sensors do, so neither asks nor hears of the other.
- **Layers set to meet again touch a step sooner.** Two colliders that overlap while their layers are set apart, and
  whose layers your code sets to meet again (`IgnoreLayerCollision(a, b, false)` or `SetLayerCollisionMask`), touch in
  that tick's step; Unity's 2D touches in the step after, and its body goes on falling one step more.
- **The skin is Unity's default.** `ClosestPoint` and `Distance` measure with 0.01, Unity's Default Contact Offset,
  whatever your Project Settings > Physics 2D say. And two colliders in the same place may be measured along another
  axis than Unity's.
- **The step is the match's tick, not Fixed Timestep.** The match steps at
  [its tick rate](settings.md#the-tick-rate).
- **When code runs against the step.** A method that changes its `PurrRigidbody2D` runs before the physics step, as
  `FixedUpdate` runs before Unity's 2D physics: a push is in this tick's step, given there as in Unity, so code that
  reads `rb.linearVelocity` after an `AddForce` in the same method sees the speed from before it. A method that is to
  read what this tick's step made says so: `[Simulate, After(Stages.Physics)]`.
- **`rotation` comes back between -180 and 180 degrees.** Unity's goes on past 360 as a body turns; here a body turned
  370 degrees reads 10. A rotation read back is the one set within two thousandths of a degree (22.5 reads
  22.50004): the simulation turns a body by the exact angle and reads it back by Box2D's own arctangent.
- **`(int)rb.bodyType` gives the simulation's numbers** (Static 0, Kinematic 1, Dynamic 2; Unity's are the other way
  round). Compare by name: `rb.bodyType == RigidbodyType2D.Dynamic`.
- **Contacts keep Box2D's own gap**, not Unity's **Default Contact Offset**, which Unity gives every polygon and box
  as a skin: a ball rests within a centimeter of where Unity rests it, a box or a polygon on another within two.
- **An edge's segments don't know their neighbours.** Unity smooths an `EdgeCollider2D` where two of its segments
  meet; each of the simulation's is a shape of its own (Box2D's chains know their neighbours, but are solid from one
  side alone), so a body sliding fast across the joint of two segments in a line can catch on it. Leave no point in
  the middle of a flat stretch.
- **Sleep comes at Box2D's speeds**: a body sleeps once it and everything touching it has moved slower than 5
  centimeters a second for half a second, where Unity's default is 1 centimeter. Set another speed with **Linear Sleep
  Tolerance**. Unity's **Time To Sleep** and **Angular Sleep Tolerance** aren't read.
- **Damping is given in Box2D's four steps a tick**, so a damped body slows a hair more each tick than in Unity (two
  thousandths of its speed more at a damping of 4, 50 ticks a second).
- **A Dynamic body sent to a place** (`MovePosition`) falls 5/8 of what Unity's does in that step (Box2D's four steps
  a tick: 2.5 millimeters at 50 ticks a second where Unity's falls 3.9), and is stopped by a static wall in its way,
  where Unity's Discrete body goes through.
- **A body turns at most a quarter of a turn a tick** (4500 degrees a second at 50 ticks a second), or as far as **Max
  Rotation Speed** (Project Settings > Physics 2D) says where that is less. Unity's own default is 360 degrees, a whole turn.
  A push at a point that would spin a small body faster than that spins it that fast. A body spinning fast turns a hair
  less a tick than Unity's (1% at 30 radians a second).
- **Discrete bodies are swept against static ones.** Box2D sweeps every fast body against scenery, so a Discrete ball
  doesn't pass through a thin wall where Unity's would; Continuous sweeps it against other bodies too.
- **A rounded box turns as rounded.** It weighs what Unity weighs it (its box without the radius), but turns a little
  more slowly, as its rounded edges make it, and reads that inertia.
- **A Use Auto Mass body made Kinematic by code reads its colliders' mass**, as it had while Dynamic, where Unity's
  reads the mass it last had in the Inspector.
- **The tick an object is made, `inertia` is worked out by the build**, as the physics would, and can be a millionth
  from what it reads the next tick: 0.666666687 then 0.666666746 for a box a meter across that weighs 4.
- **Solver settings aren't read**, such as Velocity and Position Iterations and Baumgarte. The queries' two are taken as on.
- **A cast's `point` can be a centimeter from Unity's along a face.** `BoxCast`, `CircleCast`, `CapsuleCast` and a
  collider's or a body's `Cast` give the middle of where the two shapes meet, as Unity's do, with Unity's skin on boxes
  and polygons. Where a box's face lies along another's and runs past its end (a box half over a ledge's end), Unity's
  middle is 1 cm nearer the box's middle. Their `distance` is Unity's: both stop within Box2D's slop of the face
  (5 millimeters), a box that far short of it, a circle or a capsule that far past it. A circle or a capsule cast at a
  circle or a capsule goes 1 cm further than Unity's, which stops round shapes 1.5 cm into each other.
- **A body out of the physics (`simulated` false) goes back in from where its body is.** A `position` set while it's
  out moves it there, where Unity's goes back where its object's Transform is (the simulation's moves its object with
  it, so the two are the same place). It comes back awake, where Unity's that was asleep stays asleep.
- **An endless query goes 10 kilometers.** A query with no `distance` (Unity's infinity) reaches 10,000 meters.
- **An overlap's collider is its body's object.** `Physics2D.OverlapCircle` and the other overlaps give the object
  of the body they found: a collider on a child of a `PurrRigidbody2D`'s object is found as the body's object, where
  Unity gives the child's. A ray's or a cast's `hit.collider` is the collider's own object, as in Unity.
- **A box your code's collider lifts can creep along it.** A collider with no `PurrRigidbody2D` that your code moves
  up into a box resting on it pushes the box up, as in Unity; a box free to turn tilts a little as it rises and creeps
  along (10 centimeters over a meter lifted at a meter a second, in the case tested), where Unity's goes straight up.
  One that can't turn (**Freeze Rotation**, as a character has) goes straight up. A lift that carries what's on it is
  a kinematic `PurrRigidbody2D` sent by `MovePosition`.
- **Scenery is placed by its body.** An object with a 2D collider and no `PurrRigidbody2D` on it or above it, with
  nothing under it and no script of your game's on it, never moves, so the simulation keeps no Transform of it. What a
  query met there reads its body's place: `hit.transform.position`, `rotation`, `up` and the other values in the
  world's space are Unity's, with a z of 0, but `lossyScale` reads 1 and its local values (`localPosition`,
  `localRotation`, `localScale`) read zero. Read the world's values of what a query met.
- **A message reaches a body's object before its child collider's**, in the same tick, where Unity calls the
  collider's object first: sending the child's first would cost every game a look at each touch, one with no such
  script too. A script on a child collider's object hears only if it was in the scene or the prefab: one added by
  `AddComponent` there as the game runs hears nothing.
- **`relativeVelocity` is how fast the two met where they touch**, their spin and what `MovePosition` moved them at
  counted, within what a tick's gravity adds (0.2 meters a second at 50 ticks a second) of Unity's.
- **A contact's `point` is midway between the two surfaces** where they overlap, within millimeters of Unity's.
- **`OverlapCircle` and the other single overlaps give the first found**, in the simulation's order, the same on every
  machine; Unity's gives one in its own order. Where several overlap, use the `All` form and choose.
- **A touch a one-way platform lets through sends nothing.** Unity sends `OnCollisionEnter2D` with
  `collision.enabled` false as a body passes up through a platform; the simulation has no touch there, so a body that
  jumps up through a platform and lands hears `OnCollisionEnter2D` once, as it lands.
- **A one-way platform decides by the touch's direction alone.** A body coming down tilted onto a platform's corner,
  where the touch faces outside the Surface Arc, is let through.

## What Unity sees of the simulation's objects

The package does nothing to Unity's own 2D physics. A simulated object has no `Rigidbody2D`, so Unity's 2D physics
has no body to move; it steps as your project has it (`Physics2D.simulationMode` is never set, and nothing calls
`Physics2D.Simulate`), and a `Rigidbody2D` of Unity's own falls and sends its messages as in any Unity project.

What the two share is Unity's 2D colliders, and the runner's **Physics Mirror** says what Unity's own physics sees of
them, as in 3D ([What Unity sees of the simulation's objects](physics.md#what-unity-sees-of-the-simulations-objects)):

| Physics Mirror | What Unity's 2D physics sees |
|---|---|
| **Off** (the default) | The colliders of an object with a `PurrRigidbody2D`, on it or above it, are turned off as the object first shows, and cost Unity's physics nothing. A collider with no body (scenery) stays on, the match's and Unity's both: a `Rigidbody2D` of Unity's own lands on the level with nothing set up, and passes through what the match moves |
| **When Asked** | Every collider stays on, and Unity is told where the moved ones are as a plain `Physics2D.Raycast` (or another query) or Unity's own step asks, so a frame that asks nothing pays nothing |
| **Every Frame** | Unity is told in each frame that moved a collider, at a cost in each such frame |

An object with `UnityOnlyPhysics` or a `Rigidbody2D` of Unity's own, on it or above it, has none of its colliders
touched. Under Off, colliders turned off stay off when the game ends, and scenery your simulated code turns off
stays on for Unity. With the mirror on, a collider your simulated code turns off, makes a trigger, resizes or moves by
its `offset` is so for Unity too, so a plain query finds what the simulation's does (a box with Auto Tiling keeps its
size and offset); a simulated body's colliders are static colliders to Unity, so a `Rigidbody2D` of Unity's own
resting on one isn't woken or carried along as it moves; and a plain `Physics2D.Raycast` meets the collider of a body
that isn't `simulated`, where the simulation's queries don't.

A plain script (a HUD, a camera) or `[View]` method reads a `PurrRigidbody2D`'s live `position`, `rotation`,
`linearVelocity` (`velocity`), `angularVelocity`, `bodyType`, `simulated`, dampings, `gravityScale`, and
`IsSleeping()`/`IsAwake()` directly from the component, as well as a 2D joint's live `reactionForce`,
`reactionTorque`, `jointAngle`, `jointSpeed`, `jointTranslation` and `jointLinearSpeed`. What a plain script sets or
pushes while the game runs is left undone and reported once in the Console, with the `[Simulate]` method to write. A
plain script's `OnCollisionEnter2D` (or another of the six) on a simulated object runs only as a `Rigidbody2D` of
Unity's own touches the collider, never for the match's touches.

## Not carried yet

Tiles changed by code as the game runs, the effectors other than `PlatformEffector2D`, `AddComponent<Purr*Joint2D>()` and moving 2D joint anchors or slider angle from code, `OnJointBreak2D`,
`TargetJoint2D` and `RelativeJoint2D`, `Physics2D` queries with a `ContactFilter2D`, and the messages for a script
added by code to a child collider's object.
:::

:::godot godot-csharp
## Where it behaves differently from Godot

- **100 pixels are a meter** to the match's physics, whose slop (half a pixel), speeds at rest and greatest speed are
  a meter's. A Godot 2D game's bodies are tens of pixels, which suits it.
- **A character with a box shape keeps a pixel** from what it stands on and walks into, and a round one touches it, where
  Godot's keep their **Safe Margin** (0.08); a character that starts in something first goes the shortest way out, half
  of it a tick.
  Movement meets the character's own collision mask, as code changes it too.
- **Moving a lift by writing its position** places it at the next position each tick. Rigid cargo can slip
  through a thin lift if the lift moves farther each tick than the solver can push the cargo out. Try a
  thicker platform or less travel per tick. Continuous collision detection on the cargo cannot reconstruct
  the lift's path between position writes. Test the load separately from a character riding the lift.
- **A falling body is a little behind Godot's**: it has Godot's speed, but the physics takes four steps a tick. After 2
  seconds it's 12 pixels less far, whatever its Linear Damp.
- **A body's center of mass is where its shapes are**, as Godot's Auto.
- **A `TileMapLayer`'s tiles are one surface only where a tile's one polygon is its whole square**, in a square TileSet;
  slopes and isometric and hexagonal sets' tiles are each their own. In a game whose simulated code
  uses a layer, all that touch are one ([Tilemaps](tilemaps.md)). Whole-square one-way tiles are merged along a row.
- **A 2D node's `hidden` signal** is sent as the entity goes, as the 3D bases' is; Godot also sends it as the node is
  hidden.
- **The runner freezes each `RigidBody2D` it shows** and sets each node's place from its body.
:::
