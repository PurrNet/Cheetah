<!-- Written by the framework's docs tool from its shared page physics.md: edit that page and write it again, not this file. -->

# Physics

The match has a 3D physics of its own (the Box3D package): bodies that fall, collide, slide and are held by joints,
the same on every machine, rolled back and replayed with the match, and checked every tick. You make its bodies and
colliders with your engine's own tools, and your simulated code pushes them, asks the world what is where, and hears
what touched what. 2D games have [2D physics](physics2d.md).

Your scenes keep their `BoxCollider`, `SphereCollider`, `CapsuleCollider`, `MeshCollider`, `TerrainCollider` and
`CharacterController` as you made them, and what the match moves has the package's body beside them: a
`PurrRigidbody`, with the fields and members of Unity's `Rigidbody`, held by the package's joints (`PurrHingeJoint`
and the others, each with the fields and members of Unity's). When purr builds the game it bakes them into the
simulation's own physics. Your simulated code reaches its `PurrRigidbody`, asks `Physics.Raycast` and hears
`OnCollisionEnter` and `OnTriggerEnter` as a Unity script does. Unity's own physics is left as your project has it: a
`Rigidbody` of Unity's own is Unity's, and the match has nothing of its object.

This page says what is taken, what is refused and what to write instead, and where the simulation behaves differently
from Unity's PhysX.

## Bodies and colliders

A body is **dynamic** (gravity and pushes move it), **kinematic** (only your code moves it, and it can push
dynamic bodies) or **static** (scenery: never moves). Its colliders (boxes, spheres, capsules, convex hulls, and for scenery
triangle meshes and height maps) give it its shape and, from their volume, how it turns. A collider can be a
**trigger**: bodies pass through it and it hears what comes in and goes out. Simulated code pushes a body by an
impulse, a force or a torque, or sets its speed.

```csharp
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

A body's speed and place are the match's like any field: a snapshot, a rollback and a player who joins later have them.
Move a body by its own members (its place, its speed, a push), not by the object's transform, which the physics writes
from the body after each step.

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
| **Material** (a Physics Material) | Its **Dynamic Friction** and **Bounciness**, the collider's friction and bounce (without one, Unity's default: 0.6 and 0). How two mix differs from Unity's (below) |
| **Is Trigger** | A sensor: bodies pass through it, queries meet it, and it sends `OnTriggerEnter` and `OnTriggerExit` (below) |
| A collider on a child of a `PurrRigidbody`'s object, at any depth | A part of that body, placed and turned as the child and the objects between put it, and where simulated code moves or turns one of those (`stick.transform.localPosition = reach`, a door turned on its hinge), the part goes with it from the next step, as in Unity. The child needs no `PurrRigidbody` of its own: one that has one is a body by itself (below) |
| `PurrWheelCollider` on a `PurrRigidbody`'s object or a child of it | A wheel of that body ([Cars and wheels](cars.md)) |
| A collider with no `PurrRigidbody` on or above it | Scenery: a static body, the match's and Unity's both. Where your code moves or turns its object or one above it (`transform.position += ...`, a door's hinge object turned), the body goes where the Transform is at each step, turned as it is, as Unity moves the collider. That is so of another object's script too (`wall.position = open`, a wall with nothing but its collider) |
| **Fixed Timestep** (Project Settings > Time) | Nothing: it is only for Unity's own physics. The match steps at [its tick rate](settings.md#the-tick-rate) |
| **Gravity** and **Bounce Threshold** (Project Settings > Physics) | The same, set as the match starts |
| **Default Max Angular Speed** (Project Settings > Physics) | How fast a dynamic body may spin, as in Unity, up to a quarter of a turn a tick ([below](#where-it-behaves-differently-from-unity)) |
| The object's **Layer**, and the **Layer Collision Matrix** (Project Settings > Physics) | Each of its colliders on that layer, meeting the layers its row of the matrix meets, as in Unity |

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

## Your object's `PurrRigidbody` in simulated code

In a `[Simulate]` method, `GetComponent<PurrRigidbody>()` is the object's own body (above). The method can take the
body as a parameter instead, which is the same thing:

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

## A blast

`rb.AddExplosionForce` pushes a body away from a blast as Unity 6 pushes it, on what an overlap finds or on any body
your code holds:

```csharp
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
  set it), as Unity's do. A body made kinematic keeps the center it had; one that is kinematic from the start has it at
  its own position.
- Each answers from the physics as the last step left it, as a query does, and the method runs before the step: what
  it pushes moves in this tick's step.
- Another object's body (one found by an overlap, what touched, a field) is pushed as your own is: nothing is
  set up for it in the build.

## A list of bodies

A simulated class can keep other objects' bodies in a `List<PurrRigidbody>` or a `PurrRigidbody[]`, fill it from a
search of the scene or from its messages, and push what it keeps:

```csharp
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

## Joints

A joint holds two bodies to each other, or a body to the world: a weld, a hinge, a slider, a ball joint, a spring, a
rope. Its anchors are where the scene has them as the game starts, and its angles count from there, and it says
whether the two bodies it joins touch each other. A joint can **break** past
a force or a torque: the step it breaks in holds, the next holds nothing, and it is heard, on every machine, in the
tick it breaks.

```csharp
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

```csharp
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

```csharp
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

```csharp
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

```csharp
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

## Queries

Simulated code asks the match's physics what is where: a ray, a cast of a shape along a way, an overlap of a shape at
a place. A query answers from the world as the last physics step left it, the same on every machine. Ask in simulated
code: what a plain script asks is this machine's own.

```csharp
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

```csharp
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

### What a body would meet

Ask what an object's own body would meet if it went some way: every collider it has is moved along, turned as it is
now, and nothing in the match moves. What the body already overlaps or touches as it starts is passed by, so a body
resting on a floor can ask along it.

`SweepTest` and `SweepTestAll` of a `PurrRigidbody` are Unity's. `SweepTest` gives the first thing met,
`SweepTestAll` everything, one hit for each collider met, nearest first:

```csharp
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

## Layers

Each collider is on a layer and meets the layers it is set to meet; a query meets the layers its mask has. Your code
can move a body to another layer as the game runs.

```csharp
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

Each collider is on its object's **Layer**, and meets what the **Layer Collision Matrix** (Project Settings > Physics)
has its layer meet, as in Unity: purr reads both when it builds the game, and warns if it can't read one of the settings
files (one with a merge conflict in it, say). In simulated code a layer is its number and a mask its bits:

```csharp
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

```csharp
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

```csharp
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

```csharp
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

## Touches

The match reports when two colliders start and stop touching. A trigger's touch is marked as a trigger's. A touch is heard in simulated
code, which may change the match; a method marked `[On<T>, Local]` hears it on this machine, for a sound or a spark.

```csharp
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

```csharp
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

```csharp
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

## A character

A character is a capsule your code walks: it climbs ground up to a slope limit and steps up to a step height, slides
along what it meets, and says whether it stands on the ground. It can block a dynamic body.

```csharp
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

`[assembly: Settings(maxRewind = 0.5f)]`, or **Max rewind** in **Project Settings > PurrNet Cheetah > Match**, keeps half a
second. Tick **Rewind** on each `PurrRigidbody` or
`PurrCharacterController` that can be shot (or set `rb.rewind = true` in simulated code). `PurrPhysics.Rewind(out var
world)` takes the owning player's view time; `PurrPhysics.Rewind(time, out var world)` one your input carries (a
`ViewTime` parameter of the method). The rewound `world` asks `Raycast`, `RaycastAll`, `Linecast`, `SphereCast`,
`BoxCast`, `CapsuleCast` and their `All` forms, `OverlapSphere`, `OverlapBox`, `OverlapCapsule`, `CheckSphere`,
`CheckBox` and `CheckCapsule`, as `Physics` does.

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
- **Two colliders' friction and bounce mix one way**: the square root of the product of their frictions, and the
  larger of their bounciness, whatever their materials' **Friction Combine** and **Bounce Combine**. Unity's default
  is Average, which gives about the same friction (0.3 against 0.6 is 0.42 here, 0.45 in Unity) but another bounce: a
  ball of Bounciness 0.8 bounces by 0.8 here off a floor of the default material, and by 0.4 in Unity. Halve its
  Bounciness for Unity's bounce off the default, or give the floor a material of the same. A material that combines by
  **Minimum** or **Multiply** is said by the build where that would be far from this (more than 0.1 of friction, or a
  bounce Unity wouldn't have, against the default material), with the value that gives Unity's.
- **Static Friction isn't read**: Box3D has one friction, the Dynamic Friction, for a body at rest and one sliding.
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

```csharp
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

```csharp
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
a Physics Material's Static Friction and combine modes, the messages for
a script added by code to a child collider's object, a collider's `bounds`, `OnControllerColliderHit`, and Unity's physics following a collider the simulation turns off.
