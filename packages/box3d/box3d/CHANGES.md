# Box3D, as this package has it

`src/` is Box3D's `src/` and, in `src/box3d/`, its `include/box3d/`, from
https://github.com/erincatto/box3d at commit
`e77352cd606dc1a34209094076199549a52ea0a1` (3 October 2026, version 0.1, an
alpha), under its MIT license (`LICENSE`). A game that ships with this package
ships Box3D, and its license asks for the copyright notice to go with it.

The headers are beside the sources so that `#include "box3d/box3d.h"` finds
them with no include path, which a game's C has none of.

## What's changed

### A body whose center of mass moves (2027-01-02)

A body's linear velocity is its center of mass's. Where the center moves (a shape comes, goes or is another size, or the
mass is set), upstream gives a spinning body the speed of the point that's the center now, `v + w x d`. So a body given a
speed and a spin as it's made goes another way once its shapes are on it. PhysX (Unity 6000.0.85f2) and Jolt (Godot 4.7.2)
leave its velocity as it is, whatever moves the center, and so does this.

- **`b3UpdateBodyMassData`** and **`b3Body_SetMassData`** (`body.c`) move the center and no more.
- A kinematic body that's made dynamic goes by its center from then on and had gone by its place. Where its speed is the one it
  was sent at, the package turns the one into the other (`sync_body`, `../bridge.c`).

What it must keep: a body that doesn't spin, or whose center stays, has the same bits. `purr_box3d_lopsided` and
`purr_box3d_sent` hold it.

### Bodies whose surface goes while they stay (2026-12-31)

Upstream's own conveyor belt is `b3SurfaceMaterial::tangentVelocity`, a speed along a shape's surface. Godot's Constant Linear and Angular Velocity are a body's
speeds in the world, about its place, which a turntable needs too, and code sets them from one tick to the next.

- **`b3World_MoveBelts( worldId, belts, count )`** (`box3d.h`, `physics_world.c`) says which bodies are belts in the next step, and in
  no other: `b3Belt` (`types.h`) is a body, one of its shapes or all, and the two speeds. None of the world's state: no image has it.
- **`b3LayBelts`** (`solver.c`) gives each a `b3BodyState` of its own behind those of the awake bodies, with the body's speed and the
  belt's. A contact of one is prepared with that state's index (`b3ContactState`, `contact_solver.c` and `contact_solver_wide.inl`) in
  place of its body's, so the solve itself is untouched. Its mass is none there, so nothing writes it.
- **`b3IntegratePositionsTask`** has the state of a belt that moves itself go as far as its body does, and no further: a speed
  along the contact's normal throws nothing, as with Jolt.

What it must keep: a step with no belts has the same bits, and what it costs is a count that's 0. `purr_box3d_belts` holds it.

### How two materials make one friction and one bounce (2026-12-31)

Upstream mixes by the world's two callbacks alone: the square root of the two frictions' product, and the larger bounce. Engines let a material
say how, go by the one of the two whose way ranks higher, and mix those that say nothing in a way of their own.

- **`b3SurfaceMaterial::mixing`** (`types.h`) is a shape's way, `b3MixingWay`: the low byte for the friction, the byte above it
  for the bounce. It takes the place of the struct's named padding, so no struct is larger.
- **`b3MixMaterials`** (`physics_world.h`) makes the pair's two numbers wherever a contact is updated: the callbacks' as before,
  and the later way of the two in the enum where a shape has one.
- **`b3Shape_SetMixing`** and `b3Shape_GetMixing`. Setting it wakes what the shape touches and has each of its contacts mixed
  again at the next step, which a contact at rest would otherwise reuse (`b3_relativeTransformValid`). It sets every material the shape has.

- **`b3World_SetMixing`** says it for every shape whose own is 0, and `b3World_GetMixing` what it was told. Another way wakes every
  body but the held ones and has every contact mixed again. It is among the world's settings in an image, only where it isn't 0 (a flag says so).

What it must keep: where the two shapes and the world all have 0, a pair goes the way it did, so a world that says none has the
same bits, and its images the same bytes. `purr_box3d_mixing` holds every two ways, in a world of each, to what a sliding and a
falling body need, across images and changes as a match runs.

### What a joint says it holds (2026-12-30)

`b3Joint_GetConstraintForce`, `b3Joint_GetConstraintTorque` and the start of a wheel's solve, as upstream repaired them in
`31d0e3133` (22 November 2026):

- **A hinge's torque** has what its limit, motor and spring give about its axis once. It had it twice: 19.62 newton meters
  for a kilogram a meter aside.
- **A slider's force**, and a wheel's, have what holds along the joint on its x, which it moves along, where they had it on
  its z, and what an upper limit gives with its own sign. A wheel's lower limit is what it gives, not where it is.
- **A slider's torque** is turned once: the solver has it in world space already.
- **A ball's torque** has its cone's with its own sign, and its twist's about the axis the solver twists it about.
- **A wheel's torque** has its steering's and its locked axis' too, beside its motor's.
- **`b3WarmStartWheelJoint`** gives a wheel that isn't steered its motor's impulse once. It gave it twice, so the motor turned
  the wheel twice as hard as it was told.

What it must keep: a joint that's none of those says the same bits as before, and only a wheel's motor moves a body
differently. `purr_box3d_holds` holds each kind of joint to what a box at rest needs.

### Joints past half a turn, or that can't turn (2026-12-30)

From the same commit of upstream's:

- **`b3PrepareRevoluteJoint` and `b3PrepareParallelJoint`**, and what the two joints say of their torque, take the nearer of
  the two ways round from one frame to the other, as the solver does in each substep. Past half a turn a step began with
  what holds the axis pushing the wrong way: a hinge that held 9.81 newton meters across its axis said 15, and with one
  substep the body flew off.
- **`b3SolvePrismaticJoint`** slides and holds bodies that can't turn by its spring, its motor and its limit too. One fell
  through the limit of its slider.
- **A joint of bodies that can't turn** begins its step with no torque. It kept saying what it held before their turning was
  locked.

And one that upstream doesn't have:

- **`b3CantTurn`** (`joint.h`) tells such bodies by the sum of what turns them. Upstream asks its determinant, which for a pole
  160 times as long as it's thick rounds to 0 or less in some steps: the joint would let go of it in each of them.

What it must keep: a hinge or a parallel joint whose bodies' rotations have the same sign, as they do within half a turn
unless one was placed with the other, and any other joint of a body that turns, gives the same bits as before. But for such
thin poles.

### Thin poles on a joint (2026-12-31)

- **`b3InvertSymmetric`** (`math_functions.h`) makes what a weld, a slider, a motor joint, and a ball's spring and motor hold
  their bodies' turning by. Upstream divides by a determinant (`b3InvertMatrix`, still so in 2026-12), and a pole turns
  thousands of times as easily about itself as across: a float's rounding makes that up to 18% wrong for a pole 100 times as
  long as it's thick, and leaves nothing right of it for one of 200 times, which was thrown off a weld, a slider, a motor
  joint and a ball's spring within ten seconds in 11 or 12 of the 40 directions tried. Now the easiest axis is taken out
  first, and what's left is two by two: at most 0.05% off at 200 times.

What it must keep: any two bodies but a pole or a plank more than about 18 times as long as it's wide give the same bits as
before. `purr_box3d_holds` holds poles of 2 m by 8 mm by each of the four, and by a hinge.

What it leaves: a spring still loses a thinner pole, whatever its length: a round one of 8 mm or less at 5 hertz, of 25 mm or
less at 2 hertz. What turns a body is worked out once a step, and by the later substeps the pole has moved on. In steps of
5 ms with one substep it's held.

### How fast a body may spin (2026-12-31)

Upstream has one limit, an eighth of a turn a step (`B3_MAX_ROTATION`). PhysX, Chaos and Jolt have one for each body, in
radians a second, and hold it to that once a step.

- **`b3World_LimitSpin`** says it for the next step alone: the world's, and by body the ones with their own. Nothing of it is
  in the world's memory, so the caller says it before each step.
- **`b3IntegrateVelocitiesTask`** (`solver.c`) slows a dynamic body to its limit in the first substep, after its forces, its
  damping and the gyroscopic torque. In the later ones those can't take it past the limit, or past what it had where that's
  more. What it touches and is joined to can: a ball that rolls at its limit ends each step a little over it, as in PhysX.
- **`b3GetSpinCap`**: a limit over an eighth of a turn a step raises the cap for that body, up to a quarter
  (`B3_MAX_FAST_ROTATION`). Upstream warns that a quarter or more breaks continuous collision. A rod thrown at a thin wall got
  through 3 times in 5,000 at an eighth of a turn, 11 at a quarter, 31 at a third and 100 at a half. Out of a closed room of thin
  walls got 3 bodies in 20,000 at an eighth, 2 at a quarter and 12 at a third.
- **A body's own cap is worked out only for one past upstream's**, which none is under. `b3IntegratePositionsTask` runs in every
  substep and reads only the bodies' small states: a look at each one's limit there brings all their `b3BodySim`s in.

What it must keep: with nothing said the bits are upstream's own cap's, and a body that never spins faster than its limit has the
same bits as with none. `purr_box3d_spin_limits` tests both.

### The spin that a hard hit gives (2026-12-30)

Upstream cuts a spin past its cap (`B3_MAX_ROTATION`, an eighth of a turn a step) as it moves the body, in the middle of
each substep. In the one after a hit the spin has the hit's friction twice there: it's warm started, and only the relax,
which comes next, takes it back. Cut in between, the spin lost more than it had got: a ball of 22 cm that came
down at 13 m/s and 28 m/s forward, at 100 steps a second, spun backward at 34 radians a second.

- **`b3CapSpin`** (`solver.c`) cuts a spin as each substep begins, before anything is warm started, and once more as the
  step ends. What it has about a locked axis doesn't count: that's taken out before the body turns.
- **`b3IntegratePositionsTask`** turns the body no further than the cap, and leaves its spin to the relax. One that isn't
  a number still stops the body.
- **A body with a joint** has its spin cut where upstream cuts it, and only there. The relax fits its joints to the spin it
  finds: one that's cut only later leaves the bodies too fast for each other, and ropes gained energy until they came
  apart. Cut in the other places too, a wheel that its motor turns past the cap was pushed twice as hard, as the motor
  makes up for each cut, and cars turned over. So a ball on a joint still spins backward from a hit that hard.

What it must keep: a body that doesn't reach the cap in any substep gives the same bits as before, so the pinned hashes
of the other tests change only where something with no joint spins that fast in them. `purr_box3d_spin` tests the balls,
the motors and the ropes.

### Joints torn apart by code (2026-12-30)

A body that's moved without the ones joined to it leaves its joints stretched by as much. Upstream pulls them together
with a speed that grows with the distance, so 12 m threw a car a few hundred meters off, and a wheel joint's speeds
grew until they weren't numbers, which ended the program.

- **`b3GetJointTear`** (`joint.c`) says how far a joint's sides are from where it holds them. Past half a meter
  `b3PrepareJoint` lowers the joint's `biasRate` (and a wheel joint's spring's) so that it pulls no faster than at half
  a meter.
- **`b3SolveWheelJoint`** (`wheel_joint.c`) counts `suspensionMass` again in each substep while the wheel is over
  a meter off, as the prismatic joint always does. The ones from the step's start are too large by then.
- **`b3IntegratePositionsTask`** (`solver.c`) stops a body whose speed isn't a number, where it asserted.

What it must keep: a joint within half a meter of where it holds its sides gives the same bits as before.
`purr_box3d_stretched` tests it.

### The friction of a bounce (2026-12-31)

What pushes two bodies apart in a bounce is an impulse like the one that stops them, and the engines let friction go by
both. Upstream's friction went by the one that stops them alone: `b3ApplyRestitution` had none. So a ball kept more of its
speed along the floor and turned less than in Unity and Godot: one that came at 28 m/s kept 23 of them, and 20 in the
engines.

- **`b3ApplyRestitution_Mesh`** and **`b3ApplyRestitution_Convex`** (`contact_solver.c`, `contact_solver_wide.inl`) sum what a
  manifold's points bounced with. Then the two rub on each other at its middle, as they do in `b3SolveContacts`, by as much
  as friction times that sum allows.
- The rubbing goes by what the pass of restitution before pushed them apart with (`bounceImpulse`), and comes before the push of
  its own pass. So a push has the last word, which holds a box that lands flat level: with the rubbing last, a crate that
  landed on a belt tipped over. With `restitutionIterations` at 1 a bounce has no friction, and the package has 2.
- It isn't kept in the contact's friction, which the next step warm starts with.
- In the wide solver, a contact that didn't bounce keeps its bits, whichever it's solved beside.
- It goes against what slides, so it doesn't turn a body with a joint further backward ("The spin that a hard hit gives").
  Of 3000 random hits of a wheel on an axle, 228 came off backward with it and 860 without.

What it must keep: contacts with no restitution, no friction or an approach under the restitution threshold give the same
bits as before. `purr_box3d_bounces` tests it.

### Bullets against bullets

Upstream sweeps a bullet against every body but the other bullets, as they are swept on many threads and each writes
its own place. So two fast bodies that both asked for it went through each other. In `solver.c`:

- **`b3GatherFastBullets`** copies how each fast bullet went this step before any is stopped, and sorts the boxes
  they swept along the axis they are most spread on (the tree has their boxes as the step began). It takes nothing
  from the order the threads found them in: the sort has no ties. With one of them, or none whose filters let it
  touch another's, it stops there and the step is upstream's.
- **`b3SweepFastBullets`** finds the others whose boxes a shape's meets, leaves out those never as near as their radii,
  and gives the rest to `b3ContinuousQueryCallback` with their motion (`context->other`), so both move in the time
  of impact.
- **A bullet that moves slow** is met through the tree, as a body that isn't a bullet. Which awake bodies are the fast
  ones is read from bits of the step's own, never from another body's sim, whose flags its own sweep writes.

What it must keep: all of it is in the step's stack, so no image changes. An update from upstream carries the skip
(`Skip bullets`) back in.

### Where a mover touches a round shape (2026-12-30)

`b3CollideMoverAndSphere` and `b3CollideMoverAndCapsule` gave the middle of the
sphere, and the nearest point on the capsule's axis, as the point the mover
touches. `b3PlaneResult::point` is the closest point on the shape, as the
hull's and the mesh's are, so they now give it on the surface. `mover.inc`
looks at the ground there: from inside a rock it found none, and characters
walked up rocks of any size. `test/rocks_test.c` has it.

### Damping once a step (2026-12-30)

Box3D damps in each substep, `v = dv + v / (1 + h * c)`. PhysX does it once a
step, `v = (v + dt * a) * (1 - dt * c)`, and a Unity game's Linear Damping is a
number for that: with a damping of 20, a body that's pushed is a third faster in
Box3D, and one that's thrown goes half as far again.

- **`b3World_DampOnce( worldId, first )`** (`box3d.h`, `physics_world.c`) says it
  of a world's next step, and of no other: none of the world's state, as
  `b3World_MeasureJoints` isn't, and no image has it. With `first` it's Godot's
  order, `v = v * (1 - dt * c) + dt * a` (measured in 4.7.2, by both of its
  engines).
- **`b3IntegrateVelocitiesTask`** (`solver.c`) then damps what a body had for
  the whole step in the first substep, and by the same what forces and gravity
  add in each, or by nothing with `first`. Kinematic bodies aren't damped, as
  PhysX's and Godot's aren't.
- `b3StepContext.dampOnce`, `dampFirst` and `subStep` carry it to the solver's
  tasks.
- **`b3Body_DampFirst( bodyId, timeStep )`** (`box3d.h`, `body.c`) damps one body
  ahead of a step with `first`, which passes it by, so that an impulse given
  after it is whole, as a force of the step is. The body's state says so
  (`b3_dampedFirst`, one of `b3_bodyTransientFlags`) until the step is over.

What it must keep: a step that isn't told gives the same results (every pinned test passed
untouched). `purr_box3d_damping` holds it to what Unity did, and `purr_godot_damping` to what Godot
did.

### Joints measured over a step (2026-12-06)

Unity's Break Force and Break Torque are tested against PhysX's measure of a
joint, its whole step's impulse over the step's time, which is the mean, over
the step's substeps, of what the joint holds after each. Box3D gives the last
substep's alone (`b3Joint_GetConstraintForce`), which is a body's weight where
PhysX reads the weight and a stop: 9.81 newtons against 59.81 for a kilogram
stopped from 1 m/s by its joint. Box3D's own thresholds (`forceThreshold`,
`torqueThreshold`) are another measure again, the biased solves' largest. So
a step can be asked to measure some joints:

- **`b3World_MeasureJoints( worldId, measures )`** (`box3d.h`; `b3JointMeasures`
  in `types.h`) hands the next step a slot for each joint index (-1 for a
  joint not measured) and the caller's arrays of sums. The request is held in
  a file static for each world (`physics_world.c`, `b3_jointMeasures`), not in
  the world's struct, which an image copies, nor its arena: it is no state of
  the world's, the step that takes it clears it, and a world asked nothing
  steps as before.
- **After each substep's relax solve** (`b3SolveJointsTask` in `solver.c`, and
  `b3SolveJoints_Overflow` in `joint.c`), the thread that solved a measured
  joint adds what `b3Joint_GetConstraintForce` and `b3Joint_GetConstraintTorque`
  would say of it then to its slot, and marks it solved (`b3MeasureJoint`). A
  joint is solved by one thread a substep, in the order of the substeps, so a
  slot's sums are the same on any number of threads. Those two functions now
  read a joint's sim (`b3GetSimConstraintForce`, `b3GetSimConstraintTorque`),
  with the old two over them.
- `b3StepContext.measures` carries the request to the solver's tasks.
- **`undriven`** (2026-12-30) leaves out what a hinge's, a slider's or a ball's motor and spring give
  (`b3GetSimDrive`), for the joints it's set for. PhysX has none of that in a joint's force and torque: Unity's
  motors, springs and drives never break their joint, and a limit they push into holds what they push with too.

What it must keep: nothing is read or written for a joint that isn't
measured, and nothing of a world's state changes, so every image and every
hash is what it was (every pinned test passed untouched). `b3JointSim`'s
layout is the same. The caller zeroes the sums and divides by the substeps
(`packages/box3d/joints.inc`, `measure_ask` and `b3t_read_measure`).

What never moves is marked where it was written (2026-12-05). A resident
commit of a world mostly at rest marked the static set's arrays, the static
tree and every shape's bounds whole, every time: three hundred blocks and more
of the arena for 10,000 static bodies, each of which the bridge then compared
with the match's page. It marks of them what was written since the last
commit. An image is written as it was: the image writer reads none of this.

- **The static set's records.** `b3SnapTouchSleepingSet` takes the static set
  too: its bit in `b3SnapTrack.sets`, and a count (`staticSaid`).
  `b3SnapTouchSim( world, setIndex, localIndex )` (`physics_world.h`), called
  beside it at each of the eight places `body.c` writes the record a body's
  set has of it (`b3SyncBodyFlags`, `b3CreateBody`, `b3DestroyBody`,
  `b3UpdateBodyMassData`, `b3Body_SetTransform` and the three settings), and
  at both sets `solver_set.c`'s `b3TransferBody` moves a body between, says
  which record of the static set, as a range from the lowest said to the
  highest (`staticSimLow`, `staticSimHigh`) and another count
  (`staticSimsSaid`). `b3TouchStaticSet` (`world_snapshot.c`) marks nothing
  where the set wasn't said, the records of the range with the set's other
  arrays where it was, and every record where the set was said more times than
  a record was: a write that said the set and not which record costs a commit
  that marks them all, and can't lose one. A record taken out is overwritten
  by the last (`b3Array_RemoveSwap`), which is the one write, in the slot that
  was said.
- **Every shape's bounds** (`world->fatAABBs`) are marked with their shape,
  for the shapes the sets say, and no longer whole: a shape's bounds there are
  written where the shape's own are (`b3CreateShapeProxy`, `b3ResetProxy`,
  `b3Body_SetTransform`, and the step for the shapes of awake bodies, which
  the sets hold).
- **The static tree** is marked whole only where it was built again
  (`b3SnapTouchStaticTree` in `b3World_RebuildStaticTree`, which is also a
  call the sets don't follow). What a proxy made in it, taken out of it or
  moved writes, and the clearing of the moved marks by the step that found
  the pairs, is marked where it is written: `dynamic_tree.c` keeps the one
  tree whose writes are said (`b3_saidTree`, a file static, set by
  `b3DynamicTree_Say`), and `B3_SAID` after each write of a node, a pair of
  parents or a proxy marks it when the tree is that one (`b3FreePair`,
  `b3AllocateProxy`, `b3FreeProxy`, `b3LinkChildren`, `b3SwapNodes`,
  `b3InsertLeaf`, `b3RemoveLeaf`, `b3DynamicTree_SetCategoryBits`,
  `b3DynamicTree_MarkProxyMovedSerial`, `b3DynamicTree_ClearMoved`). Whoever is
  about to write the static tree says so first: `b3SnapTouchProxyType( world,
  type )` before each broad-phase call of `body.c` and `shape.c` for a proxy
  that may be static (seven places), and `b3SnapSayStaticTree` before
  `b3DynamicTree_ClearMoved` in `b3UpdateBroadPhasePairs`. A commit takes it
  back (`b3DynamicTree_Say( NULL )` at the end of `b3World_TouchChanged`), so
  a write nobody said first is a write the commit doesn't mark, which
  `b3t_check` finds, whatever was said earlier. Not said: the trees that move
  (`b3DynamicTree_EnlargeProxy` and `b3DynamicTree_MarkProxyMoved`, the
  step's own on its workers, never of the static tree) and a rebuild, which
  are marked whole as before.
- **Arrays that grew** need none of it: the bridge's allocator is the arena's,
  which marks what it hands out whole, and the bridge marks what it takes
  back.
- A file static and not a field of the tree, so that `b3DynamicTree` and the
  world's struct keep their layout. One at a time, as one world's state is
  resident at a time; written by the thread that has the world to itself,
  outside the step's tasks, which only read it.

What holds it: `scenery_left_alone_changes_nothing` and
`scenery_that_grows_changes_nothing` (`packages/test/scenery_test.c`) play a
level with static pieces that come, go, are moved and have settings written,
one made at once and one that grows from one piece to three hundred, with
`b3t_check` on, and `scenery_costs` holds how many blocks a commit marks in a
tick in which one of 10,000 comes, goes, is moved or has a setting written
(18, 23, 19 and 10, where every static record alone is past a hundred).

Sparse commits mark less (2026-11-04): `b3SnapTrack.sets` says which sleeping
sets something was done to (`b3SnapTouchSleepingSet`), and a resident commit
marks those and their islands' arrays, where it marked every sleeping set
whenever any was touched and every island's arrays always. `awakeShrunk` says
the awake set lost a body since the last commit (`b3DestroyBody`,
`b3TrySleepIsland`, `b3TransferBody`); without it the awake set's body sims and
states are marked to their counts, not their capacity, as nothing was written
past where they end. The solver sets' array and the islands' array are marked
entry by entry the same way: the awake and static ones, free ones, and the
sleeping ones whose set says it was touched. Images are untouched: the image
writer still goes by `setsTouched`.

Held bodies (2026-11-04): `b3World_HoldBodies` and `b3World_IsHolding`
(`box3d.h`, `solver_set.c`) hold bodies where they are for a client's predicted
ticks under `predictionRange`, which leave out what's far from its player. Each
given body falls asleep in a set marked `held` (`b3SolverSet`), whatever it
touches: a sleeping set of given bodies alone is marked, an awake island of
them alone is put to sleep as it is, with a split pending too (`b3SleepIsland`,
what `b3TrySleepIsland` does past its checks), and the given bodies of any
other island are first parted from it into one of their own (`b3PartHeld`).
Which are left awake for what they do to the others is `b3KeepReached`: all
that's joined to a dynamic body that stays awake, and the nearest of what
touches one, by `B3_REACH_LEAST` and `B3_REACH_SHARE`. (Until 2026-12-31 an
island with one body that wasn't given stayed awake whole, and so did one with
a split pending, which is most of them where bodies roll about.) Neither flag
is in an image, and `b3World.holding` says the world has any, until its
resident pages or an image (`world_snapshot.c`) restore one that holds nothing.
Waking a set (`b3WakeSolverSet`) links anew the contacts its bodies have with
ones that were awake, which are in the awake one's island alone and in a color
that took this one as static; and `heldWoke` then says there's something to
hold again, before which the sets that awake islands touch are woken
(`b3WakeTouched`), so a contact is never between two sleeping sets. While the
world holds bodies, `b3LinkContact` (`island.c`) takes a contact that starts
touching a held body as one with a static body, without waking its set or
merging its island, in the awake body's island alone: the solver already takes
a body that isn't awake as one with no mass (`b3DecodeAwakeIndex`).
What is for the whole world leaves a held set asleep (2027-01-01): sleeping
turned off (`b3World_EnableSleeping`) and another way to mix
(`b3World_SetMixing`). A joint of a held body with one that isn't dynamic and stayed awake sleeps with
the held one: as that wakes they're one island again (`b3RelinkHeldJoints`), and it wakes when the other is turned off
(`b3Body_Disable`). A held set that a joint makes one with a sleeping set that isn't held is held no more
(`b3MergeSolverSets`). What else wakes one, as a floor turned off does, has the
bridge give the far bodies again in that step.
`b3TrySleepIsland` leaves an island that touches a held body awake.
`b3SplitIsland` connects only the base island's own bodies, and gives a contact
the awake body's island, where upstream took any body with an island: the same
for a world that holds nothing.

Hull limits (2026-10-25): `b3CreateHull` (`hull.c`) builds a hull again with a
smaller vertex budget when the one it built has more faces or half edges than
`B3_MAX_HULL_FACES` and `2 * B3_MAX_HULL_EDGES` allow, scaled down by how far
over it was, until it fits or would have fewer than four vertices. Upstream
logged and returned nothing: the vertex budget alone (128) doesn't keep a
hull's edges within their 128, and a smooth hull reaches that at about 45
vertices, so a pin turned on a lathe of 121 points made no shape. A hull that
fits the first time is built exactly as before. The builder adds the furthest
remaining point first, so a smaller budget keeps the best hull of that many.

Package completion (2026-10-22):

- `world_snapshot.c`/`box3d.h`: `b3World_InternHeightField` retains and
  deduplicates cooked height-field bytes in the canonical geometry store,
  with the same ownership and conservative resident marks as mesh interning.
- `b3World_Digest` includes persistent joint warm-start impulses, visited in
  native-id order, including sleeping joints. It excludes derived solver
  frames, masses and indices rebuilt after canonical restore. The no-joint
  digest is unchanged.
- `body.c`: an unsupported type change on a compound or height-field body
  clears `world->locked` before returning. The package keeps mesh/height
  bodies static while those colliders remain attached.

Terrains as other engines have them (2026-12-23):

- `types.h`, `height_field.c`: `b3HeightFieldDef.otherDiagonal` cuts each cell
  from its (x, z) corner to its (x + 1, z + 1), as PhysX and so Unity do, where
  Box3D's own cut is the other diagonal (Godot's and Unreal's too). It is
  Box3D's own cut seen in a mirror across x (`b3HeightFieldData.mirrored`, a
  byte of what was padding): the heights stay where they were given, a square's
  two columns are read swapped with its winding turned round, and the edges'
  flags are worked out on the mirror image and kept at the squares they're of.
- `height_field.c`: a height is kept as the nearest of its 16-bit steps, for
  every field. Upstream drops the fraction, so a height it had stored and read
  back came out up to a step lower than it was given.
- `world_snapshot.c`/`box3d.h`: `b3World_GeometryAt` gives the store's blocks one
  at a time. What's in one never changes once it's interned.

The package bridge also marks the arena whole before temporary canonical
packing. Geometry interning can modify an existing geometry directory, not
only new allocations; restoring the resident afterward must discard all
those temporary writes. Repeated full/delta packing of worlds containing
several hulls and terrain now preserves the live geometry directory.

Static mesh package integration (2026-10-15): `b3World_InternMesh` in
`world_snapshot.c`/`box3d.h` retains and deduplicates a cooked mesh in the
world's canonical geometry store. The package frees its temporary cook after
interning and gives shapes the retained pointer. Lookup compares the hash
and bytes through the existing buckets, without caching a temporary source
address that can be reused. Interning marks the world conservatively for
resident commits. The store owns its data through restore/destruction;
geometry no live shape uses is retained, as box hulls already are.

Each change is marked `Purr:` where it is. A match keeps Box3D's state through
resident pages for local snapshots and rollback, and sends a canonical image
and its geometry between players. The state a step computes and the image it
sends have to be the same on every supported platform, and one machine's
image has to load on another. Other changes reduce a step's cost in a browser
(WebAssembly's SIMD and workers that sleep), or fix a body put to sleep in a
world that was just restored.

### Drives

A prismatic, revolute, spherical or distance joint can have a drive in place of its spring, as PhysX's D6 joint and Chaos' joints
have them: it pulls by `stiffness * (target - place) + damping * (speed - velocity)`, with no more than `maxForce`, each
for a kilogram it moves (`acceleration`) or whatever that is. Box3D's spring knows no speed to go to and no most force, and
is always of acceleration; its motor is as stiff as its most force lets it be.

- **`b3Joint_SetDrive`, `b3Joint_GetDrive`** (`box3d.h`; `b3JointDrive`, `b3Drive` in `types.h`): the target is the
  spring's (`targetTranslation`, `targetAngle`, `targetRotation`). A spherical joint's swing and twist each have their
  three numbers; `velocity` is in body A's joint frame and `speed` about body B's twist axis.
- **`b3SolveDrive`** (`solver.h`) is a soft row's impulse from the two numbers rather than from hertz and a damping
  ratio, so a drive of damping alone works. The impulse is kept where the spring's is (`springImpulse`), warm started and
  measured as it is. A prismatic joint's drive slides bodies that can't turn too, as its spring and motor do.
- **`forceLimit`** (2026-12-24, marked `Purr:`): `maxForce` is of force with `acceleration` too, as PhysX's force limit is.
- **A distance joint's drive** (2026-12-24, marked `Purr:`, `distance_joint.c`): it goes to `length`, its `speed` how fast the
  joint lengthens, and its pull is held between `lowerSpringForce` and `upperSpringForce` too. The joint is soft with it as
  with a spring, whatever `enableSpring` says.
- What it must keep: a joint with no drive is solved bit for bit as before. Not in a recording (`B3_REC`).

### Resident state

The package's `Physics.state` is a `Resident` (`purr/resident.h`). After a
step it holds the arena pages Box3D wrote, with a stamp and a digest. A local
snapshot shares its page table; committing copies the pages marked as
possibly written and keeps the other pages shared. Before another tick or a
question reads a different snapshot, the arena restores the pages whose
identities differ. The stamp alone isn't used to decide whether a restore is
needed: two runs of one tick can have different local pages.

- **`core.h`, `core.c`: state and scratch have different allocators.**
  `b3Alloc` and `b3Free` use the allocator given to `b3SetAllocator`. The
  bridge supplies `purr_arena_alloc` and `purr_arena_free`: the arena keeps
  the allocator's own state and all the allocations a restored world needs,
  including geometry. New allocations are marked whole. The bridge marks a
  released block whole before freeing it, as it may have been written before
  it grew or was destroyed, and the later touch pass sees only its
  replacement. Restoring an older snapshot must put those old bytes back
  too. `b3FreeElement` (`block_allocator.c`) marks the free-list link it
  writes into a released manifold.

  `b3AllocScratch` and `b3FreeScratch` always use the system. The stack,
  workers' arenas and OS objects hold nothing a later step needs, and their
  memory is outside the resident arena.
- **`arena_allocator.c`: what a step takes past its arena is a list.** Each
  overflow block begins with a head that names the one before
  (`b3OverflowBlock`), so a step may take any number of them. Upstream keeps
  an array of them, which the state's allocator held from a struct that's
  scratch. (`test/allocators_test.c`)
- **`physics_world.c`, `box3d.h`: the world's struct is saved and relinked.**
  Box3D's world structs are in its global world slots, outside the arena.
  `b3World_StructSave` copies the active one into an arena allocation, and
  `b3World_StructLoad` puts it back after a restore. `b3World_Relink` replaces
  its scratch, callbacks and references to this build's constants. A mirror
  keeps the scratch this process has after every step, so restoring old
  pages doesn't restore old system allocations. A build taking over an arena
  makes scratch of its own and supplies its own callbacks.
- **A state can go to another arena (2026-12-31).** A client that predicts
  has a state at each end of what it guesses, and each stays in an arena of
  its own (`purr/resident.h`, Several arenas of a kind). They have the one
  world slot: turning to another arena is `b3World_StructLoad` and
  `b3World_Relink`, with the same scratch. Where a page restored into an
  arena was made in another, `b3World_Rebase` (`world_snapshot.c`) sets every
  pointer of the state's to the same place in its copy: a new field of the
  state's that is a pointer goes there too. It comes before
  `b3World_Relink`, which writes to the workers' contexts by them. A released
  block's link in `block_allocator.c` is the distance to the next one
  (`b3NextFree`), so the lists needn't be walked. `b3World_Abandon`
  (`physics_world.c`) empties the slot and leaves the state's memory as it
  is, where `b3DestroyWorld` frees each block of it.
- **`world_snapshot.c`: `b3World_TouchChanged` reuses the image writer's
  marks.** It marks the bodies, shapes and contacts that may have changed,
  with their materials and manifolds, and the other arrays that may have
  been written. A removed element can leave a write above its array's final
  count, so these arrays are marked to capacity. Sleeping sets and the pair
  set are marked only when their existing tracking says they were touched.
  A call whose writes aren't followed, or a world with most bodies awake,
  marks the whole arena but the pages that lie wholly inside a block of the
  geometry store (`purr_arena_keep`): a level's meshes aren't copied by a tick
  that wrote none of them. Destroyed shapes and contacts are marked as records
  without reading the old allocations their fields still name.

  The arena also keeps event arrays and task buffers, even where the
  canonical image omits them or a step clears them before use. Their writes
  are marked too: a local restore and the full-arena check preserve every
  byte the allocator has handed out. The system scratch above is the part
  that is relinked instead.
- **`dynamic_tree.c`: a rebuild marks its own scratch writes.** Its old node
  array is marked before it becomes the spare, as the tick may already have
  written it. Its leaf indices, leaf nodes and the active heuristic's arrays
  are marked only through the number of leaves gathered, rather than their
  capacity. The new node array becomes the current tree and is marked by
  `b3World_TouchChanged`. A rebuild that exits without doing work marks none
  of its spare or scratch. The touch hooks support calls from workers.
- **`bridge.c`: network bytes remain canonical.** The resident packer writes
  the stamp, Box3D's image with its sections placed consecutively, and the
  geometry the image names. Receiving it builds a world from those bytes and
  commits its arena into the resident. Raw arena pages and pointers stay on
  their own machine; a join or network delta uses the packer.

  The world hash includes the resident stamp and digest, without
  reading the arena pages. The stamp follows the previous stamp and the
  operations performed since it. `b3World_Digest` mixes the counts, awake
  body simulations and the contact impulses they carry into the next step.
  The awake bodies go in by runs of 512 (`B3_DIGEST_RUN`), each mixed on its
  own on the step's threads (`b3ParallelFor`) and joined in order; the first
  goes on from the counts, so a world with no more awake is one run.
  It is a check of that state, rather than a hash of every arena byte; other
  differences are expected to show as bodies step. Tree rebuild scratch,
  event buffers and allocation addresses aren't in that digest.

- **What a state doesn't keep** (2026-12-24). `b3World_RoomAt` names the room
  past the contacts, bodies and shapes, whose arrays only grow, so a commit
  that marks everything leaves it out. The pair set keeps its keys alone
  (`b3SetItem`, `table.c`): zero is an empty slot, and the hash is worked out
  again where an item moves. The probing and the results are upstream's; the
  set is half the bytes, in the arena and in an image.

`b3t_check` compares every committed arena page with the live arena, byte for
byte, and reports the first page changed without a mark. It includes spare
and released storage, which a canonical image skips. The package's rollback,
sleep and course tests use the check; the image-in-parts tests below still
exercise the canonical writer and its tracking independently.

### Manifold blocks

`block_allocator.h`, `block_allocator.c`, `physics_world.h`. A world has an
allocator for each number of manifolds up to the most a contact of it has
had, and upstream makes each with two blocks of 256 elements. One contact of
100 manifolds, as a truck on a mesh has, so took the room of 2.6 million, over
a gigabyte, and all of it is the match's state. A block now holds as many elements as fit in the bytes of the
plainest kind's block (`blockExponent`, a power of two from 1 to 256), and
none is made before an element needs it. Addresses stay stable, and nothing
about the order or the results changes. (`test/allocators_test.c`)

### Calls to take an image and to restore one

Upstream has a world's image inside its recording only (`b3SerializeWorld` and
`b3DeserializeIntoShell`, for a recording's first frame and its keyframes).

- **`world_snapshot.c`, `box3d.h`: `b3World_GetSnapshotAt`, `b3World_Restore`,
  `b3GetSnapshotBases`, `b3GetSnapshotHead`, `b3World_GetSnapshotGeometry`**,
  around upstream's two functions, which a recording still calls as it did.
  A restore is in place: the world keeps its id, its tasks and its callbacks,
  and bodies keep theirs.
- **`recording.h`, `recording.c`: an image is written straight into the
  caller's memory**, once (`b3RecBuffer.fixed`). Upstream's buffer is its own
  and grows as it goes. An image that doesn't fit is partly written; its whole
  size is still what's returned.
- **`world_snapshot.c`: a restore leaves nothing of the world it was done
  to.** The image's names replace the world's, where upstream adds them to
  what's there, and the events of the world's last step go, as they aren't in
  an image. A world restored in place would otherwise write names into its
  next image, or report touches, that a world made from nothing wouldn't.

### The geometry an image names

Upstream's image doesn't hold a shape's hull, mesh, height field or compound:
it names it by a number, and the recording the image is in keeps each once. A
match has no recording, and a player who joins has only the match's bytes.

- **`world_snapshot.c`, `physics_world.h`, `physics_world.c`: a world keeps
  the geometry its images name** (`b3SnapGeometry`, `b3World.snapGeometry`),
  each once, in the order images first named them, and
  `b3World_GetSnapshotGeometry` writes it: a kind, a size and the bytes for
  each, which is all a restore needs beside the image.

  It's beside the canonical image and not in it. Before resident state it
  was a second list in the match (`Physics.geometry`), because it almost
  never changes: writing every hull into each tick's image would keep and
  compare it again every tick, and a mesh is megabytes. Now the geometry
  lives in the resident arena and its pages stay shared until written; the
  network packer still writes it after the image. The geometry bytes are
  only ever added to, so no byte of that canonical list ever moves.

  It's the same bytes on every machine because the order is: images are taken
  of the same worlds at the same ticks everywhere, shape by shape, and a world
  made from the bytes takes its order from them. What it costs is that
  geometry no shape has any more stays.

  A hull is found again by its own hash and known by its bytes; the same bytes
  at the same place aren't compared twice, as a mesh is big and an image is
  taken every step.
- **`world_snapshot.c`: a world with a compound has no image**
  (`b3World_GetSnapshotAt` returns 0). A compound's bytes hold a tree with its
  pointers, so they're laid out otherwise where pointers are another width.
  A recording still keeps them.

### The same layout on 32-bit and 64-bit platforms

- **`body.h`, `joint.h`, `shape.h`, `contact.h`: a pointer in a struct that
  goes into an image as its bytes is 8 bytes on every platform**, a union with
  a `uint64_t`: `userData` of a body, a joint and a shape, a shape's
  `materials` and `userShape`, a contact's `manifolds`, and a mesh contact's
  triangle cache (a pointer and two counts, 16 bytes). A shape's geometry (a
  capsule, or a pointer, or a mesh's pointer and scale) is 32 bytes on every
  platform. A pointer of 4 bytes on the web made each of these structs
  another size there.
- **`world_snapshot.c`: the layout hash** is of the structs that go as their
  bytes only, and of a number for these changes, so an image of upstream's own
  making is refused. Upstream also mixes in `sizeof( void* )` and the sizes of
  the structs that hold pointers, which are written field by field, so an image
  only loaded where pointers are as wide as where it was made.

### The same bytes whatever is in memory

- **`world_snapshot.c`: zeros where a struct has a pointer, and where it has
  bytes no field owns** (`b3SnapZero`): after a body's `generation`, a joint's
  `collideConnected`, a shape's `filter` and `flags`, a contact's `friction`
  and its cache, a manifold point's `persisted`, a joint sim's `fixedRotation`,
  a hash set item's `hash`, a contact spec's `manifoldCount` and a sensor
  visitor's `generation`. What's in such bytes is whatever was in memory
  before. In the package's tests they were zeros on every build already, as
  upstream clears what it makes; the image doesn't rest on that. The offsets
  are checked when the file compiles (`_Static_assert`), on every platform.
- **`world_snapshot.c`: a shape's geometry is written in the 32 bytes it
  takes in the shape**: a sphere or a capsule as it is, or the geometry's
  number and a mesh's scale, and zeros after. Upstream writes the shape's
  bytes with its pointer in them, and the geometry after.
- **`world_snapshot.c`: a body state's two padding floats are zeros.** The
  4-wide and 8-wide solvers write zeros there and the scalar one writes
  nothing.
- **`parallel_joint.c`, `revolute_joint.c`: asking a joint's torque writes
  nothing** (`b3GetParallelJointTorque`, `b3GetRevoluteJointTorque`, which
  `b3Joint_GetConstraintTorque` calls; 2026-12-05). Upstream works the joint's
  two perpendicular axes out there and stores them in the joint's sim
  (`perpAxisX`, `perpAxisY`), from the frames the last step's prepare left,
  over the ones its last solver iteration left. That is a write between steps,
  which no commit of the resident state marks: the world in memory was then
  other bytes than its committed pages, so an image taken right after a step
  differed from an image of the same world brought back from its pages (22
  bytes of two joints, in the world of `test/joints.purr`), and a delta made
  against one was read against the other. They're locals now, and the torque
  is the number it was. Nothing read the stored ones: a step's prepare works
  them out again before it warm starts with them. `purr_box3d_*_join` hold a
  stepped world's image to the image of the world unpacked from it (`same`).

### The same bytes whatever the CPU

- **`simd_scalar.h`, `simd_neon.h`: the least and the greatest of two numbers
  (`b3MinW4`, `b3MaxW4`, `b3SymClampW4`, and Neon's `b3UnionAABBV`) are SSE2's
  on every path**: the first where it's less, or greater, and else the second.
  The three differed in which of 0 and -0 they gave, and in nothing else.
  Friction around a contact's normal is clamped to what the contact's force
  allows, and where that's nothing the scalar code left -0 where SSE2 and AVX2
  leave 0: the same simulation, and one byte of a manifold's `twistImpulse`
  another on the web than on x64, at the test's tick 7. Neon's own
  (`vminq_f32`, `vmaxq_f32`) take -0 for less than 0, which is a third
  answer. x64's is the one kept, as its code is the one that can't change.
  The Neon path gives the test's pins too: CI's ARM Macs run it.
- **`core.h`, `simd.h`, `simd_wasm.h`: wide floats on WebAssembly's own SIMD**
  (`B3_SIMD_WASM`), for any WebAssembly built with `-msimd128`, as Purr's web
  builds are. Upstream's one path for WebAssembly is SSE2's headers as
  Emscripten emulates them, which clang's own target has none of, so there
  Box3D took its scalar path. `simd_wasm.h` is ours, beside `simd_sse2.h` and
  `simd_neon.h`: the 4-wide floats that the contact solver and the hulls'
  separating axis test are written with (`wide4.c`), and the trees' bounds
  (`b3AABBV`). `core.h` has one branch for WebAssembly, Emscripten's too,
  where this stands in for the emulation; built without `-msimd128` it's the
  scalar path, as before.

  Each function gives, bit for bit, what `simd_sse2.h`'s gives for the same
  numbers, so a browser steps the world x64 does:
  - The least and the greatest are `f32x4.pmin` and `f32x4.pmax` with their
    operands the other way around, which are `minps` and `maxps` exactly: the
    first where it's less, or greater, and else the second, whichever zero
    that is and whatever is NaN. WebAssembly's `f32x4.min` and `f32x4.max`
    take -0 for less than 0, as Neon's do, and would bring back the zeros of
    the change above.
  - Comparisons are the ordered ones, false for a NaN. A blend takes each bit
    by its mask's bit. `b3NegW4` and `b3AbsW4` change the sign's bit and
    nothing else. `b3AnyTrueW4` and `b3AllZeroW4` go by each lane's top bit,
    as `movmskps` does.
  - Sums, products, quotients and square roots are IEEE 754's on both, each
    rounded by itself: nothing here is relaxed SIMD, whose fused multiply-add
    differs between machines, and Purr's flags fuse nothing.
  - Loads, stores, transposes and the bounds' shuffles only move lanes.

  A single 3D vector (`b3V32`, which SSE2 keeps in a register: ray casts, and
  the triangles of meshes and height fields) is still plain code there, as it
  is with Neon, and `simd.c` is as it was.

  The package's pins are what they were, in debug and release web builds.
  Beside them, a check outside the tests ran every function of the header on
  awkward numbers (every three of 24 values with both zeros, denormals,
  infinities and NaNs among them, 40,000 of any bits at all, and 40,000 small
  ones of which many are equal), built for x64 and for the web: the same bits
  from both for all 27 kinds of result, where the scalar path differs in 11.
  Which NaN arithmetic gives of two isn't compared: that's the CPU's, and no
  NaN is ever in a world.

  It took a quarter off a step in a browser. The package's `README.md` has the
  numbers, and why it's no more: clang had already made SIMD of most of the
  scalar path by itself.

### Threads where upstream knows none

- **`timer.c`: a lock that locks, on a platform the file doesn't know.**
  Purr's web target is WASI with threads, and upstream only knows Emscripten,
  so its lock there did nothing. The narrow phase's workers take manifolds
  from one allocator under that lock, so two of them took the same one, and a
  world stepped on threads was another than on one, from the test's tick 7.
  The lock spins, as a web page's main thread may not wait, and it guards a
  few instructions.
- **`solver.c`: a worker that has waited long for the next stage sleeps**
  (`b3SolverTask`, `B3_PURR_WAIT_ROUNDS`), on the web only. A step's workers
  wait for each stage in a loop, with the CPU's pause in it and, every few
  rounds, the system's yield. WebAssembly has no pause and a page no yield, so
  there the loop holds a processor for as long as it waits, and with a worker
  on every one a page has, the system takes a processor from a worker that has
  a block to run whatever else the machine has: the stage then waits a time
  slice for that block. After 4096 rounds of the wait, which is about what
  waking a worker takes, so that the waits between stages go as they did, a
  worker sleeps until the main thread gives the next stage (`b3t_stage_sleep`,
  and `b3t_stage_wake` after each change of `atomicSyncBits`, both the
  bridge's, which has them from `purr/jobs.h`). On a thread that can't sleep,
  a page's own, it goes on with the loop. A world steps the same either way,
  as it does with any number of workers.

### What a match keeps of an image from tick to tick

- **`world_snapshot.c`, `recording.h`, `box3d.h`: an image in sections that
  keep their place** (`b3World_GetSnapshotAt`, `b3GetSnapshotBases`,
  `b3GetSnapshotHead`, `B3_SNAPSHOT_SECTIONS`). Upstream's image is one run of
  bytes that starts with its parts of changing size (the id pools, then the
  solver sets, the awake one before the sleeping ones), so a contact that
  starts or ends moves every byte after it. Here an image can have a table
  after its header of where each of 17 sections starts, which the caller
  gives: the writer goes to each one's place (`b3SnapSection`), over zeros,
  and the reader goes where the table says (`b3SnapSeek`). A section that runs
  into the next one's place is reported, with every section's size, and the
  caller places them again. The sections are in upstream's order, and an image
  without the table reads as before. The bridge's earlier image-based state
  kept each section where it was while that left it between none and a
  quarter of the one before it to spare. The resident packer uses the same
  format with consecutive sections, as it writes a whole image for transfer.
- **`world_snapshot.c`: every shape, and every contact, takes the same room.**
  Upstream writes each shape's materials and geometry after it, and each
  contact's manifolds after it, so one that changes (a contact that starts
  touching gains a manifold) moves every one after it. Here the shapes are
  written together, then the material arrays of the few that own one; and the
  contacts together, then a manifold for each (zeros for one that has none),
  then what only mesh contacts have (their other manifolds and their triangle
  caches).

### A body put to sleep in a world that was just made from an image

- **`solver_set.c`: `b3TrySleepIsland` only marks a body's move event where
  the world still has it.** A body that's awake after a step says which of
  the step's move events was its own (`b3Body.bodyMoveIndex`), which is in the
  image, and the events aren't: a restore clears them. Upstream looks the
  event up regardless, to say the body fell asleep, so `b3Body_SetAwake(
  false )` before a restored world's first step wrote past the events: an
  assert in a debug build (seen in `purr_box3d_parts`, which didn't put a
  body to sleep right after a restore for it, and does now), and otherwise a
  byte written wherever that was. The package puts bodies to sleep
  (`Body.asleep`), and a client that runs a tick again does it in a world
  that was just made. The body says it has no event from there on either
  way, so its bytes in the next image are the same. `purr_box3d_sleep` restores
  its world before every tick of a match that puts bodies to sleep.

### An image as what changed of the last one

Before resident state, the package took an image after every step. Most steps
change little of a world: a few bodies are awake. Writing all of it, and
comparing all of it with the last one, goes by how big the world is. These
APIs let a world say what changed instead, and the image the parts make is,
byte for byte, the image written whole. `purr_box3d_parts` compares the two
after every step. The resident touch pass uses the same marks, while the
package's ticks keep pages instead of writing images.

- **`world_snapshot.c`, `box3d.h`: `b3World_GetSnapshotParts`,
  `b3SnapshotPart`, `b3World_SetSnapshotAwakeShare`,
  `b3World_CheckSnapshotAt`.** The parts to write over the world's last image,
  which the caller has: the world keeps no copy. It says there's no telling
  (the caller takes the image whole) for a world with no image yet, one with
  more bodies, shapes or contacts than its last image had room for, one that
  had something done to it that isn't followed (below), and one with more
  than half of its bodies awake, where writing it whole costs no more. The
  last image is the one `b3World_GetSnapshotAt` or this last gave, whole and
  at the same bases, or the one the world was restored from. `b3World_CheckSnapshotAt` is the
  image written whole that isn't taken for the last one, for a test to compare
  the parts with; `b3World_SetSnapshotAwakeShare` has a test's world say what
  changed whatever is awake. `physics_world.c` frees what follows the images
  with the world (`b3DestroySnapshotTrack`).
- **`recording.h`, `recording.c`, `world_snapshot.c`: the writer is the one
  that writes an image whole** (`b3RecBuffer.parts`, `b3SnapParts`). What it
  appends goes into memory of the world's own as parts that each say where in
  the image they are, and what it leaves out is what the last image has
  already. So there's one piece of code that says what a body's bytes are in
  an image, for both:
  - Bodies, shapes and contacts each take the same room, so one is written at
    its own place: `b3SerBodyRun`, `b3SerShapeRun`, `b3SerContactRun` and
    `b3SerContactManifoldRun` write a run of them, which is all of them for an
    image written whole and each stretch that may have changed for one in
    parts. What's written over a struct's bytes after they're appended (zeros
    for its pointers and holes, a shape's geometry) goes through `b3SnapAt`,
    which finds them in the image or in the part.
  - The other sections are written whole. What goes into an image as it is in
    the world (a solver set's bodies, a tree's nodes, the fat bounds) isn't
    copied: the part points at it (`b3SnapW_Ref`), and whoever reads the parts
    compares it where it is. So the parts are good until the world is next
    stepped or changed.
  - A section that's smaller than it was has zeros after it, where the last
    image had its end (`b3SnapSection`).
  - The sleeping sets and the pairs are left out when nothing was done to them
    since the last image (`b3SnapKeepSection`): nothing writes a sleeping set
    but what says so, and a pair comes and goes with its contact.
  - A world with no mesh, height field or compound, and no shape with a
    material array of its own, isn't searched for the contacts and shapes that
    have more in an image than their room (`b3SnapTrack.oddShapeCount`): making
    one writes the next image whole, which counts them.
- **`recording.c`: `b3RecBufReserve`**, which `b3RecBufAppend` now is, with a
  copy after: where the next bytes go, for a caller that writes them itself.
  **`world_snapshot.c`: `b3SerIslands`** asks once for all the islands and
  writes them there, where upstream appends each number of each island: the
  same bytes, and a tenth of the time, in every image. There are as many
  islands as stacks, and they were most of what an image in parts cost.
- **`physics_world.h`: `b3SnapTrack`, which bodies, shapes and contacts may
  have changed since the last image**, a bit each. Between two images, one has
  changed only if
  - its body (or one of a contact's two) was awake at the first image, at the
    second, or between: the step writes those on its worker threads, and
    nothing says which. So everything awake goes into the sets when an image
    is taken, for the next one (`b3SnapCommit`), and again when that one is
    (`b3SnapSeed`): a body, its shapes and the contacts in its list;
  - or it was written from outside the step's workers, on one thread, which is
    said where it's done. Each of these is marked `Purr:` and names
    `b3SnapTrack`:
    - `contact.c`, `b3CreateContact` and `b3DestroyContact`: the contact, both
      its bodies (their lists' heads and counts), and its neighbors in both
      lists, whose links change. Any of them may be asleep or static: the floor
      is in a list with every crate on it.
    - An element taken out of an array moves the last one into its place, and
      the moved one's index is written: a contact of a solver set
      (`b3DestroyContact`, `b3WakeSolverSet`, `b3TrySleepIsland`,
      `b3RemoveNonTouchingContact`), of a graph color
      (`b3RemoveContactFromGraph`, `b3TrySleepIsland`) or of an island
      (`b3UnlinkContact`); a body of a solver set (`b3DestroyBody`,
      `b3TrySleepIsland`) or of an island (`b3RemoveBodyFromIsland`); a
      sensor's shape (`b3DestroySensor`). The one from the disabled set is any
      contact between two sleeping bodies, anywhere in the world.
    - `body.c`, `b3RefreshBodyContactIndices`: every contact of a body that
      moved in its set, which may be the static one.
    - `solver_set.c`, `b3WakeSolverSet` and `b3TrySleepIsland`: each body that
      wakes or falls asleep, with its shapes and contacts, so that one that's
      awake between two images and at neither is written.
    - `body.c`: `b3CreateBody`, `b3DestroyBody`, `b3Body_SetTransform` (which
      doesn't wake) and `b3UpdateBodyMassData`. `shape.c`,
      `b3CreateShapeInternal`: the shape, its body, and the shape that headed
      the body's list.
    - `shape.c`, `b3DestroyShape`: the shape, its neighbors in its body's
      list, whose links change, and the body, which has the list's head and
      its count. The contacts that go with it say so themselves
      (`b3DestroyContact`), and so does the body's mass. A sensor that goes
      moves the last one into its place, whose shape is told where it is now
      (`b3DestroyShapeInternal`, as `b3DestroySensor` already said for a
      sensor that goes with its body).
    - `body.c`, `b3Body_SetAwake`, either way: nothing of its own to say.
      `b3WakeSolverSet` and `b3TrySleepIsland` say what they write, as they do
      when the step calls them, and the island that's split before it's put
      to sleep (`b3SplitIsland`) is of bodies that are awake, which are
      written anyway, with their contacts.
    - `body.c`, `b3Body_SetLinearDamping`, `b3Body_SetAngularDamping` and
      `b3Body_SetGravityScale`: what the body's set has of it, which matters
      for a sleeping one (the static set and the awake one are written every
      time). `b3Body_SetBullet`: the body's own flags; its set's copy of them
      is said in `b3SyncBodyFlags`. None of the four wakes a body.
    - `body.c`, `b3Body_SetMassData` (2026-12-08): the body, its shapes and
      its contacts (a flag of each), as `b3UpdateBodyMassData` says them,
      which `b3Body_ApplyMassFromShapes` is; its set's record of it is said in
      `b3SyncBodyFlags`. The package's `Weigh` calls both whenever a mass is
      set or a part comes.
    - `solver_set.c`, `b3TransferBody` (2026-12-08): the body, its record in
      the set it goes to and the place it leaves in the one it was in, which
      that set's last record is moved into (`b3SnapTouchSim` for the static
      set), and the moved body; its contacts say themselves
      (`b3RefreshBodyContactIndices`). It marked everything until then.
    - `body.c`, `b3Body_SetType`, `b3Body_Disable` and `b3Body_Enable`
      (2026-12-08): the body and its shapes. The rest says so where it's
      written: its contacts destroyed (`b3DestroyContact`), its set woken
      (`b3WakeSolverSet`), the body moved between sets (`b3TransferBody`), an
      island made or left (`b3CreateIsland`, `b3RemoveBodyFromIsland`), its
      proxies taken out of a tree and made in another (`b3SnapTouchProxyType`;
      the static tree's nodes by `B3_SAID`), its mass
      (`b3UpdateBodyMassData`). A body with a joint writes the next image
      whole, from the call: its joints move between sets and islands, which
      nothing follows.
    - `shape.c` (2026-12-08): `b3Shape_SetDensity`, `SetFriction`,
      `SetRestitution`, `SetSurfaceMaterial`, `SetMeshMaterial` and
      `SetFilter`, the shape (a material array of its own is marked with it,
      and every image writes all of those); `SetSphere`, `SetCapsule` and
      `SetHull` the same. What `b3ResetProxy` does after a filter or a new
      geometry (contacts destroyed, bodies woken, the proxy made again) says
      what it writes, as when a shape is made; a hull's map and what's taken
      or given back of the arena are marked whole. `b3Shape_SetMesh` still
      writes the next image whole: a mesh is one of the shapes an image in
      parts looks for only when its last whole one had any
      (`b3SnapTrack.oddShapeCount`).
  - **Any other call writes the next image whole.** `recording.h`: `B3_REC`
    and `B3_REC_CREATE`, which every call that changes a world goes through,
    say which call it is (`b3SnapNoteOp`), and only the ones looked at for the
    list above are followed: the step, making and destroying a body, its
    transform, its speeds, forces and impulses, waking it and putting it to
    sleep, its dampings, its gravity scale and whether it's a bullet, its
    mass, its type, enabling and disabling it, making a sphere, a capsule or a
    hull, destroying a shape, and a shape's density, materials, filter,
    sphere, capsule and hull. So are the world's settings that are numbers of its
    own, which every image writes: its gravity, its contact tuning, and its
    restitution and hit event thresholds. Whether a body may sleep and how
    readily (`b3Body_EnableSleep`, `b3Body_SetSleepThreshold`), its motion
    locks, the world's `b3World_EnableSleeping`, a shape's events, a mesh set
    on a shape, joints, and whatever upstream adds: all of it is right, at the
    cost of one whole image. The calls recorded by hand say so
    themselves (`b3Shape_SetHull`, `b3Shape_SetMesh`), as do
    `b3MergeSolverSets`, the joints' making and destroying,
    a shape with a mesh, a height field or a material array (made, or
    destroyed).
  - **A restore is followed** (`b3SnapFollow`, from `b3World_Restore`). A
    world that was just made from an image would write that image, byte for
    byte, were it asked for one: it's what the pins of a world restored before
    every tick rest on. So that image is the world's last one, at the bases its
    table says, and the next is written in parts that go on from it: what the
    sets hold is what was awake in it and what's said after. The writer runs
    once with nothing to write into, for where each section ends and how many
    shapes have more than their room, which the image doesn't say. A world
    restored from an image with more than half of its bodies awake writes its
    next one whole, as any such world does. The other readers of an image
    (the recording's replay, through `b3DeserializeIntoShell`) leave the
    world with no last image, as before.

### How often a body's mass was worked out

- **`body.c`, `body.h`: `b3GetMassUpdates`** counts the calls of
  `b3UpdateBodyMassData` (2026-12-05), in every world of the process: a shape
  made, destroyed or changed, a body's type or locks, and
  `b3Body_ApplyMassFromShapes`. It only grows. The package sets the mass a game
  gives a body over what its shapes make (`b3Body_SetMassData`, from `Weigh` in
  `controls.inc`), which each of those undoes, and goes through those bodies
  again only in a tick where the count moved or where its world was made again
  from pages or an image. Nothing of a world reads it, and no image has it: a
  plain count, as the package's systems that write a world run on one thread,
  one match at a time.

### Which of a body's shapes weigh

- **`shape.h`, `body.c`, `shape.c`: `b3ShapeWeighsAs`** (2026-12-24, marked `Purr:`). Upstream weighs every shape that
  has a density. Here a body's solid shapes do; its sensors only where nothing solid weighs anything, and a shape that's
  off (no category, no mask, no group that meets) only where nothing else does, so a body never loses its mass to its
  last shape's being turned off. With nothing solid the mass is about the body's own origin with an inertia of 1
  (Unity 6000.0.85f2, measured, 2D and 3D: a collider turned off or made a trigger leaves the center and the inertia,
  and with none left the center is 0 and the inertia 1). A filter set works the mass out again only where that changes
  what the shape weighs as. `b3UpdateBodyMassData` looks at each shape once more. `b3Body_HasSolidMass` says whether
  a solid shape weighs, for the package's own mass (`controls.inc`).

### A query of every category

- **`shape.h`: `b3ShouldQueryCollide`** (2026-12-25, marked `Purr:`). Upstream asks a query's category of the shape's mask
  too. Here a query of every category (`UINT64_MAX`) doesn't: it finds a shape by the shape's category and its own mask,
  so one whose mask is empty, that nothing meets, is still found (Godot's `Area` with no Collision Mask, Unity's
  collider whose layer meets none). `QueryFilter`'s own test, of a tick past, is the same (`box3d.purr`).

### A body a step can't move

All of it 2026-12-30, marked `Purr:`. No number a game writes may end the program, or leave a body nowhere. The
package refuses those that aren't numbers before Box3D has them (`numbers.inc`); these are for what a step makes of
numbers that are.

- **`solver.c`, `body.h`, `physics_world.h`, `joint.c`: a body whose speed isn't a number stays where it was.**
  `b3FinalizeBodiesTask` asserted it, and in a build without assertions the body had no place from then on. Now it's
  left where the step found it, at rest, and the impulses its contacts and joints would start the next step with are
  cleared (`b3ClearUnstableBodies`, `b3ClearJointImpulses`). `b3World_GetUnstableBody` says how many there were in the
  last step and which was the first, for the package to say. The look is one comparison a body that's awake.
  `b3_isUnstable` is set and cleared within the step, so it's in no image.
- **`prismatic_joint.c`: the assertions on the speeds a solve leaves are gone**, as what isn't a number there is
  caught by the above.
- **`body.c`: a body too light or too heavy for one over its mass, or its center, to be a number weighs nothing**, as
  one whose shapes' densities are 0 (`b3UpdateBodyMassData`): under 1e-30 kg or over 1e30. An inertia whose
  determinant is so small that one over it isn't a number is none, as one of 0 is.
- **`height_field.c`: only the field's own cells are walked.** Upstream walks every cell there'd be under a shape's
  bounds and passes over those the field hasn't, so one question with a shape a billion times a cell's size took 5 s
  on a field of 3 by 3 points.
  `b3HeightFieldCell` holds a row or a column to the field, and a shape cast whose walk is far longer than the field
  looks at each of its cells once instead. What's found is the same.

### Whether a hull left a point out

- **`hull.c`, `collision.h`: `b3CreateHullCut`** (2026-12-07) is `b3CreateHull`
  that also says (`cut`) whether the hull it made leaves a point outside it:
  one past the vertex budget, or built again smaller to keep within the face
  and edge limits (Hull limits, above), keeps the points furthest out that
  fit. The builder knows it where it stops adding points with one still
  outside (`pointsLeftOut`). `b3CreateHull` is it with no answer asked, and
  makes what it made before. purr's bake builds a Convex `MeshCollider`'s hull
  with it, from the points the match will have, to say at the object where
  the hull is smaller than the mesh (`compiler/cli/unity_meshes.inc`, which
  compiles `hull.c`, `core.c`, `math_functions.c` and `distance.c`); the
  package says it of a hull of a list's own points (`shapes.inc`).

### A hull transformed into memory of the caller's

- **`hull.c`, `collision.h`: `b3TransformHullInto`** (2026-12-09) is
  `b3CloneAndTransformHull`'s work into a buffer the caller has, of the
  original's `byteCount`, which isn't the original: no allocation, false
  where the transformed hull is degenerate. On a rigid or uniform positive
  scale (`sx == sy == sz > 0` with a unit quaternion), it rotates the
  existing face normals and offsets (`d' = s * d + n' · p`), preserves edge
  cosines, and transforms centroid, volume (`s^3`), surface area (`s^2`),
  inner radius (`s`), and `centralInertia` (`s^5 * R * I * R^T`) directly
  instead of running Newell/Kallay recomputation (falling back to full
  recomputation on overflow/underflow); non-uniform and reflected scales run
  the full recomputation. `b3CloneAndTransformHull` allocates and calls it.
  The package moves a hull cooked at rest by a `HullCollider`'s move with it
  each tick, cooking nothing (`shapes.inc`, `live_hull`).

## What isn't changed

- The scalar and SSE2 code differ in a zero's sign in two more places
  (`b3AbsW4` of -0, and `b3NegV`), whose results only feed comparisons. A new
  use that keeps one would show in the test. The first is the scalar wide
  floats', which nothing Purr builds for takes now that the web has its own;
  the second is a single vector's, which is plain code on ARM64 and on the web.
- On the web a step still takes longer than a desktop's: WebAssembly's SIMD is
  4 wide where x64 solves 8 contacts at a time with AVX2, and a browser's
  compiler isn't clang.
- Joints, sensors, meshes and height fields go into an image as upstream
  writes them, with the changes above. Of those the package makes sensors, and
  `purr_box3d_course` pins its match of them, in debug, in release and on the
  web, with every image in parts compared with the image written whole. The
  others it doesn't make; `purr_box3d_parts` makes them all in Box3D by
  itself, to compare an image in parts with the image written whole, which
  says nothing of other machines. A check outside the tests (a mesh, a height
  field, a sensor and a joint, restored before every step, on x64 and for the
  web) had the same bytes everywhere.
- `b3Body_SetType` returns with the world still locked for a body with a
  height field or a compound that's made other than static: upstream's. The
  package sets a body's type, and makes neither of those shapes.

## What the package asks of it

Nothing here is changed for these, but the package rests on them, and a new
Box3D has to be read for them again:

- **A shape is only reported to a sensor when both have `enableSensorEvents`**,
  which is off unless a shape is made with it, for a sensor too. The package
  makes every shape with it, so that a sensor sends `Touched` and `Parted`.
  It's a bit of each shape's `flags` in the image. What a sensor does in a
  step is written into its own arrays, which are a section an image in parts
  writes whole every time, and into no body, shape or contact.
- **Sensors see each other** (`b3SensorQueryCallback` has no check for it), so
  the package makes its sensors in one collision group below zero
  (`filter.groupIndex`), which Box3D never sets against each other: two that
  overlap would each report the other, and their entities hear of it twice.
- **What a sensor has in it is in the image** (its three arrays of visitors),
  and the events of a step aren't: a world made from an image has the same
  begins and ends to say after its next step as the world the image was taken
  of. `purr_box3d_course` restores its world before every tick to see that.
- **`b3Body_SetTransform` doesn't wake a body, or what rests on it.** The
  package wakes both when code moves a body, with `b3Body_SetAwake`, for the
  ones that are asleep (`b3Body_GetContactData` says what touches a body;
  there's no `b3Body_WakeTouching`). It's a call an image in parts follows.
- **Bodies sleep and wake an island at a time** (`b3TrySleepIsland`,
  `b3WakeSolverSet`): `b3Body_SetAwake( false )` puts to sleep every body of
  the island the body is in, whatever its speed, and `true` wakes all of the
  set it fell asleep with. An island is the bodies that touch each other, as
  the last step found them: every touching contact between two bodies of
  which neither is static joins their islands (`b3LinkContact`), a kinematic
  body's too, so a lift is in an island with what stands on it, and a floor
  that's static ties nothing together. A body that's put to sleep has no
  speed any more (its `b3BodyState` goes), and Box3D says none of which
  bodies went with it: the package asks, of each that was awake
  (`b3t_leave`), in the ticks whose step put a body to sleep for code.
- **A body that's made asleep** (`b3BodyDef.isAwake`) is alone in a set of its
  own, and a shape put on it leaves it asleep. Its contacts are made at the
  next step and aren't looked at until one of their bodies is awake, so
  bodies made asleep on each other wake one after another, a contact a step
  (`purr_box3d_sleep` has three do that). Each is also a sleeping set and an
  island of its own for as long as it sleeps, and those are sections an image
  writes whole whenever one of them changes: with thousands, a tick in which
  many wake costs more than it does where they sleep a stack to a set (Sumo
  measured both, and lets its ring have one step before it puts it to sleep).
- **A speed that isn't zero wakes a body** (`b3Body_SetLinearVelocity`,
  `b3Body_SetAngularVelocity`), and so does an impulse; the package puts
  bodies to sleep after everything else a tick wrote, right before the step.
- **Nothing checks whether the world's bodies may sleep when one is put to
  sleep** (`b3World_EnableSleeping` only says what the step does, and wakes
  every body as it's turned off): a body can be put to sleep in a world whose
  bodies don't fall asleep by themselves, and stays so until something wakes
  it. `purr_box3d_sleep` does that.
- **There's no call to wake every body** but turning sleeping off, which the
  package does, and on again, when gravity changes (`b3World_EnableSleeping`):
  not followed either, and everything is awake after it, so the next image is
  written whole anyway. A world's gravity is in its image, which is how the
  package tells a change.
- **A body made with no shape weighs nothing**, so an impulse does nothing to
  it: the package gives a new body's impulses once its shapes are on it, with
  the calls it gives any impulse with, which are followed.
- **Two shapes that meet hard are only reported when one of them has
  `enableHitEvents`**, which is off unless a shape is made with it. The
  package makes every shape with it, for `Hit`. That's in the image three
  times over: a bit of each shape's `flags` (`b3_enableHitEvents`), a bit of
  each contact's (`b3_simEnableHitEvent`), and, in each point of a contact
  that touches, how fast the two closed on each other as the step began
  (`b3ManifoldPoint.normalVelocity`, which is 0 for a contact nobody asked
  about). In the test's last image that's 24 shapes, 28 of 31 contacts and 58
  points: 280 bytes of 40,812. The speed is worked out where the solver
  prepares a contact, a lane of 4 or 8 at a time or by itself, and written
  for each contact that asks and for no other (`contact_solver_wide.inl`), so
  it's the same bytes whatever the CPU solves at a time: the test's two runs
  and a web build agree. Nothing reads it but the events, so the bodies step
  as they did: `purr_box3d_stack`'s pin of them didn't move.
- **Hit events are a step's own**, as its touches are: found after the solve,
  in the order of the contacts' ids, one for each contact whose fastest point
  was over the world's threshold, and gone at the next step.
- **`b3Body_SetType` lets go of everything the body touches**, with an end
  event for each, and finds what still touches it in the next step, with a
  begin event. The package says neither for a pair that has both in a tick
  that changed a type (`b3t_touches`).
- **A shape that's destroyed takes its contacts with it and wakes what it
  touched** (`b3DestroyShape`), with an end event for each that touched, and
  for each shape in it when it's a sensor. Those events name a shape that's
  no more: the package keeps whose each one was for the tick
  (`b3t_gone_shapes`).
- **The world's contact tuning has no call to read it back.** The package
  sets it, with the world's thresholds, before every step: they're numbers of
  the world's own, and the calls are followed.
- **`b3World_EnableSleeping( false )` wakes every body**, and turning it on
  again only says so: the package turns it off for a gravity that changed (to
  wake everything) and for a match whose bodies aren't to sleep.
- **Queries write nothing**, and the image in parts says so by name
  (`b3SnapNoteOp`): a world asked a thousand things has the image it would
  have had. They run on whichever thread asks, several at once: they only
  read the world.
- **Nothing in a query passes a sensor by.** `b3World_CastRay`,
  `b3World_CastShape` and `b3World_OverlapShape` go by a shape's category and
  mask alone, so the package's callbacks pass sensors by themselves
  (`b3Shape_IsSensor`).
- **What a shape says of a cast doesn't go by how far the search is cut
  off**, which is what lets the package's nearest hit not depend on the order
  Box3D comes to shapes in. `b3RayCastHull` only compares with the cut-off;
  `b3RayCastSphere` and `b3RayCastCapsule` work their fraction out before
  they compare it, and then hold it to the cut-off, which only changes a
  fraction that's past it; `b3ShapeCast` advances from 0 and stops at it.
  The package cuts the search off a ten-thousandth past the nearest hit so
  far, never at it, so that a shape exactly as near is reported whichever
  comes first and isn't held to anything. A new Box3D has to be read for this
  again: a cast whose answer went by the cut-off would give another answer
  on another tree.
- **A shape's own answer is plain floats.** The casts and the overlap test
  work in the shape's frame with `b3Vec3` and `b3Quat`, which are C, and a
  hull's support point with the 4-wide type, which gives the same on every
  path (above). The trees are only asked which shapes could be it, with
  bounds that are fatter than the shapes by more than any rounding, so
  whether a tree's own tests round one way or another on some CPU can't
  leave out a shape that's hit.
- **`b3ShapeCast` says a shape that starts in another is hit at 0, with no
  normal**: within a few millimeters counts (`B3_LINEAR_SLOP`), so a shape
  cast from where a body rests is in what it rests on. A ray says nothing of
  what it starts inside (the package passes a fraction of 0 by, as
  `b3World_CastRayClosest` does).
- **Whatever works a body's mass out goes through `b3UpdateBodyMassData`**,
  which leaves the mass, center and inertia its shapes make and so undoes
  `b3Body_SetMassData`. The package counts its calls (above) to know when to
  set a game's mass again: a new Box3D that works a mass out some other way
  has to count that too, or a body loses its mass until the game writes it.
  `b3Body_SetMassData` takes the mass, the center and the inertia about the
  center as given, and keeps them in the body, which is in the image: a world
  made from one has the mass that was set. Both write the next image whole
  (above).
- **What a sensor has in it is `b3Shape_GetSensorData`'s**: its visitors as
  the last step found them, which are in the image.

## Updating it

Copy the two folders over, apply the changes again, and run `purr_box3d_stack`
and `purr_box3d_course` natively, in debug and release, and for the web: their
pinned hashes cover the simulation and the per-step resident digests. The
full-arena check also finds writes the resident marks missed. A new version
steps differently, so the hashes change with it, and so do games' matches.
`purr_box3d_course` also pins
what every question was answered (`ANSWERS_HASH`): a cast or an overlap test
that rounds another way somewhere shows there. And the casts have to be read
again for whether their answers go by how far the search is cut off (What the
package asks of it).

`simd_wasm.h` follows `simd_sse2.h`. A function upstream adds to that file's
wide floats or bounds needs its twin, or the web build doesn't compile; one it
changes has to change there too, which nothing says but the pins, so the two
files are read side by side at each update.

Then `purr_box3d_parts`, for the image in parts. Whatever upstream added that
writes a body, a shape or a contact of a body that isn't awake has to say so
(`b3SnapTouchBody` and the like), or be a call the next image is written whole
after, which every recorded call is until `b3SnapNoteOp` names it. The test
does what a game might to a world at random and compares the two images after
every step, and it says where the first byte apart is. Taking each of those
lines out in turn and running it says which of them the test would notice the
lack of: 36 of the 60 by themselves when this was written, and 9 of the 10
that came with a shape destroyed and a body's settings (the tenth has a
destroyed shape with a material array of its own write the next image whole,
which the writer finds by itself: it looks for such shapes while the world has
had any). The other 24 are
second sayings of what another line says, or of what being awake says: a body
that wakes is also awake at the next image, an element moved within the awake
set is an awake body's, a sleeping set that loses a contact is destroyed when
it wakes right after. Four such pairs were taken out together, and noticed:
the two times everything awake goes into the sets, waking with the second of
them, falling asleep with the first, and the two places a sleeping body's mass
says its set changed. The rest weren't tried together.

When two builds disagree, print the world's hash after every tick on both to
find the first tick that differs, and compare the canonical images of their
resident states. The table after the image's header (16 bytes in, 17 offsets)
says which section a byte is in, and each section starts with a count, so a byte's place
says which body, shape or contact it's in and which field. That's how the two
changes above that weren't for layout were found.
