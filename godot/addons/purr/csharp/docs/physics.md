<!-- Written by the framework's docs tool from its shared page physics.md: edit that page and write it again, not this file. -->

# Physics

The match has a 3D physics of its own (the Box3D package): bodies that fall, collide, slide and are held by joints,
the same on every machine, rolled back and replayed with the match, and checked every tick. You make its bodies and
colliders with your engine's own tools, and your simulated code pushes them, asks the world what is where, and hears
what touched what. 2D games have [2D physics](physics2d.md).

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

## Bodies and colliders

A body is **dynamic** (gravity and pushes move it), **kinematic** (only your code moves it, and it can push
dynamic bodies) or **static** (scenery: never moves). Its colliders (boxes, spheres, capsules, convex hulls, and for scenery
triangle meshes and height maps) give it its shape and, from their volume, how it turns. A collider can be a
**trigger**: bodies pass through it and it hears what comes in and goes out. Simulated code pushes a body by an
impulse, a force or a torque, or sets its speed.

```csharp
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

A body's speed and place are the match's like any field: a snapshot, a rollback and a player who joins later have them.
Move a body by its own members (its place, its speed, a push), not by the object's transform, which the physics writes
from the body after each step.

In simulated C# code, `Position` and `GlobalPosition` on a physics body, and on a `TileMapLayer` whose tiles collide, both
read and write world coordinates.
For a child body at local X = 2 under a parent translated by 10 along X, both read 12. Use `GlobalPosition`
to make that explicit. On a node without a body, `Position` is parent-relative. Ordinary Godot view code
also uses parent-relative `Position` on a body.

To move a scriptless platform, assign the deck itself to `[Export] public AnimatableBody3D Deck;`
in the Inspector. In a simulated method, read `var p = Deck.GlobalPosition;` and write
`Deck.GlobalPosition = new Vector3(p.X + 2f * Match.DeltaTime, p.Y, p.Z);` to move it at 2 metres per second.
Or move a simulated node the deck is under, and [the deck goes with it](#a-body-under-a-node-that-moves).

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

A body's place is its body's: `Reparent` or `AddChild` that moves a physics body node, or puts a node under one, is
refused (PGC0007).

## Joints

A joint holds two bodies to each other, or a body to the world: a weld, a hinge, a slider, a ball joint, a spring, a
rope. Its anchors are where the scene has them as the game starts, and its angles count from there, and it says
whether the two bodies it joins touch each other. A joint can **break** past
a force or a torque: the step it breaks in holds, the next holds nothing, and it is heard, on every machine, in the
tick it breaks.

Both bodies it joined hear it, each with the other, and with the force and torque it was itself held by.

```csharp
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

## Queries

Simulated code asks the match's physics what is where: a ray, a cast of a shape along a way, an overlap of a shape at
a place. A query answers from the world as the last physics step left it, the same on every machine. Ask in simulated
code: what a plain script asks is this machine's own.

```csharp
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

A ray is Godot's: `PhysicsRayQueryParameters3D.create(from, to[, mask])` cast by the world's
`direct_space_state.intersect_ray`, in the function that casts it. Its hit reads `position`, `normal` and `collider` (as
a key, `hit["position"]`, or an attribute), and is empty where it met nothing. Set on the query `exclude = [self]` to
pass this body, `collide_with_areas = true` to meet areas, and `hit_from_inside = true` to meet what it starts in,
there, with a normal of zero. Rays meet the front of a concave shape's and a height map's faces, never the back.

In simulated C#, check `hit.Count > 0` before reading the result of `space.IntersectRay(query)`.
Use `hit["position"].AsVector3()` for the point, `hit["normal"].AsVector3()` for the normal and
`hit["collider"].As<Node3D>()` for the node.

### A `RayCast3D` node

Put a `RayCast3D` under your simulated object and ask it in simulated code, as you would in Godot: by an exported field,
a list of them, or its path.

```csharp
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

In C# the same is `GetWorld3D().DirectSpaceState`, `PhysicsRayQueryParameters3D.Create`, `IntersectRay` (a
dictionary: `hit.Count > 0` where it met something), and for a whole shape `IntersectShape` (what it overlaps: an array
whose items' `["collider"]` is the node) and, with a `Motion`, `CastMotion` (how far along it the shape goes, `[0]`).
Make the shape (`BoxShape3D`, `SphereShape3D` or `CapsuleShape3D`) and the `PhysicsShapeQueryParameters3D` in the
method, with a `Transform` of `GlobalTransform` or `new Transform3D(Basis.Identity, at)`. Each takes a
`CollisionMask`, and `Exclude = new Godot.Collections.Array<Rid> { GetRid() }` to pass this body.

```csharp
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

**Refused, each with what to write:** a ray or shape query cast on anything but the world's space state, or with its
query made elsewhere (PGD0077, PGD0089: make the query in the function that casts it); a mask that isn't a number
written there, an `exclude` of another node, `collide_with_bodies = false`, another query
property (PGD0078); a hit's key other than `position`, `normal`, `collider`, or a hit written (PGD0079); a shape query
whose shape isn't a box, sphere or capsule made in the function, `cast_motion` with no `motion`, another transform, or
a result used for anything but `size()`, `is_empty()`, `if` and `for` (PGD0089). In C#, a query of another form is
refused with PGC0003.

### What a body would meet

Ask what an object's own body would meet if it went some way: every collider it has is moved along, turned as it is
now, and nothing in the match moves. What the body already overlaps or touches as it starts is passed by, so a body
resting on a floor can ask along it.

`TestMove(from, motion)` says whether the body would meet something going along `motion` from the place `from`, and
`MoveAndCollide(motion, testOnly: true)` gives what it would meet, a `KinematicCollision3D`, or `null`. Both are taken
of a `SimulatedRigidBody3D` and of a `SimulatedCharacterBody3D`:

```csharp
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

The body meets what its own **Collision Mask** has, and never an `Area3D`. Where it starts well inside something,
Godot first pushes it out; here what it's inside is passed by.

## Layers

Each collider is on a layer and meets the layers it is set to meet; a query meets the layers its mask has. Your code
can move a body to another layer as the game runs.

```csharp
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

In both 2D and 3D, check a single bit with `GetCollisionLayerValue(3)` or `GetCollisionMaskValue(3)`.
For reliable one-sided contacts after a layer change, make the change in a method on the concrete
body. Other nodes can call that method.

## A collider turned off

A `CollisionShape3D`'s, `CollisionShape2D`'s or `CollisionPolygon2D`'s **Disabled**, read and set in simulated code: a
shape of the script's own body by its path, or any body's by a field you drop the node on. Off, nothing meets it and no
query finds it; on again, it meets what its body's layer meets. It changes in the step of the tick that sets it.

```csharp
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

```csharp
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

## Touches

The match reports when two colliders start and stop touching. A trigger's touch is marked as a trigger's. A touch is heard in simulated
code, which may change the match; a method marked `[On<T>, Local]` hears it on this machine, for a sound or a spark.

```csharp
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

Use `[On<Events.Touched>]` and `[On<Events.Parted>]` for the start and end of a physics contact or
area overlap. Each comes once for each other node, however many collision shapes the two have, as Godot's `body_entered`
does. A solid contact requires at least one dynamic body. The other node, `t.Other`,
can be a floor baked from a `StaticBody3D` with no script. In simulation, test for a simulated script
such as `t.Other is Crate`. Use `t.Trigger` to distinguish an area contact from a solid one. A solid
contact alone doesn't tell you whether the other body is static.

`[On<Events.Hit>]` is for two bodies that meet faster than 1 m/s, such as a skiff that takes damage ramming a wall:

```csharp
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

## A character

A character is a capsule your code walks: it climbs ground up to a slope limit and steps up to a step height, slides
along what it meets, and says whether it stands on the ground. It can block a dynamic body.

```csharp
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

```csharp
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

```csharp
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

```csharp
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

## Hitting what a player saw

A player aims at where the others were a moment ago, because of the network's delay. To check a shot against that
moment, keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw it. Bodies with
no history (walls, the floor) stay solid, so a shot can't pass through them.

1. Set how far back the history goes, in seconds (below).
2. Mark the bodies that can be shot as rewound.
3. In the shooter's simulated code, ask for the world at its owner's view time and cast there. It is none where that
   is longer ago than the history keeps.

```csharp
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

`[assembly: Settings(maxRewind = 0.5f)]` keeps half a second. Tick **Rewind** in the Inspector of each body that can be
shot (or set `Rewind = true` in its code). `Simulated.Rewind3D()` gives a space that casts `IntersectRay`,
`IntersectShape` and `CastMotion` at the owner's view time; where that is too long ago, they meet nothing.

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
