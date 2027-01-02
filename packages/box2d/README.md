# Box2D

[Box2D](https://box2d.org), Erin Catto's 2D physics engine, for a Purr match: bodies and their shapes are components, every tick steps them, and the match stays the same on every machine, through rollbacks, joins and reloads.

An experiment: what's here works and is tested, and what it costs is below. Its names and its shape are not settled.

## Using it

A game lists it in its `purr.packages`:

```
box2d
```

```csharp
using Box2D;

scene Main { }

component Crate { }

component Hopper
{
    int ticks;
}

singleton Tally
{
    int touched;
}

event(EarlySpawned) Build(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float2(0, -0.5) }, Box { size = float2(40, 1) });
    Spawn(Body { position = float2(0, 4) }, Box, Crate);
    Spawn(Body { position = float2(0.3, 6), velocity = float2(0, -2) }, Circle { radius = 0.4, bounce = 0.5 }, Crate, Hopper);
}

// A body moves by what its component says
system Hop(mut Body body, mut Hopper hopper)
{
    hopper.ticks += 1;
    if (hopper.ticks % 40 == 0) body.impulse = float2(0, 5);
}

event(Touched touched) Meet(mut Tally tally, with Crate)
{
    if (touched.other != this) tally.touched += 1;
}
```

(`test/stack.purr` is a game like this one, which the package's tests run, `test/course.purr` one with a sensor, a body spawned with an impulse, a system before the step and bodies at rest that code moves, `test/kit.purr` one with parts, bodies that change type, every question code can ask, hits and each field the world is tuned by, and `test/yard.purr` one that does to sleeping and static bodies what the step doesn't.)

- **`Body`** is a rigid body: `type` (`Static`, `Kinematic`, `Dynamic`), `position`, `angle`, `velocity`, `spin`, and `gravityScale`, `linearDamping`, `angularDamping`, `sleepSpeed`, `fixedRotation` and `bullet`. These settings follow later writes. After each step position, angle and speeds are where Box2D left the body. A system that writes them moves the body: the next step starts from what they say. `impulse` and `turn` are given to the body at the next step, once: the ones a body is spawned with at its first, once its shapes are on it.
- **A body's `type` can be written**, any to any: the next step has it as the new kind, with its shapes. What touched it parts and is found again, and what rested on it wakes.
- A body at rest is asleep, and whatever code writes into it wakes it: a speed, an impulse, a `type`, and a `position` or an `angle` too, which also wake what was touching it. `sleepSpeed` is how slow it has to be to fall asleep.
- **`asleep`** says which it is, after each step, and a system that writes it puts the body to sleep or wakes it at the next one: `body.asleep = true` on a body that's moving stops it where it is, with none of its speed, until something touches it or code wakes it. A body spawned with it starts asleep. Box2D sleeps and wakes an island at a time, the bodies that touch each other (through bodies that move, not through static ones), so one that's put to sleep takes what it touches with it, and one that's woken wakes what it fell asleep with. What's put to sleep in a tick is asleep as that tick's step starts, whatever else was written that tick: a push, a move, a new gravity. A static body is never asleep. (`test/sleep.purr` is a game that does all of it.)
- `position` is a `[Position]` and `angle` a `[Rotation]`, for views: they see a body turn the short way through half a turn, where its angle goes from pi to -pi, and get to where the server says it is over a few frames when this machine predicted otherwise.
- **`Box`** and **`Circle`** are shapes on the entity's body: `size` or `radius`, `offset`, `density`, `friction`, `bounce`, `sensor`. An entity has one of each at the most.
- **A body whose surface goes, and which stays where it is**: a conveyor belt, a turntable. `Belt { velocity = float2(2, 0) }` on a static or a kinematic body carries what's on it along, and `spin` turns it about the body's place, both by the world's axes and on top of how fast the body goes itself. One that goes up throws what's on it. It wakes nothing: what fell asleep on it before it started stays till something else wakes it. A `Part`'s own `Belt` is for its shapes alone, in place of its body's. It can be written, added and removed at any time, for the next step, and a game that never names it pays nothing for it. (`test/belts.purr` is a game that does all of it.)
- **How two shapes that touch mix their friction and bounce**: the friction is the square root of the one times the other, and the bounce the larger, unless one of them says otherwise. `Mixing { friction = Mix.Minimum, bounce = Mix.Average }` on an entity says it of all its shapes, and a `Part` has its own. `Mix` is `Usual`, `Average`, `Mean` (the square root of the product), `Multiply`, `Minimum`, `Maximum`, `Added` (the two together, 1 at most), `Own` (this shape's, whatever the other's is) or `Taken` (this shape's taken from the other's). Where the two say different ways the later of them in that list counts, as in Unity, and `Usual` counts there as `Mean` for the friction and `Maximum` for the bounce. It can be written, added and removed at any time, for the next step. `physics.frictionMix` and `physics.bounceMix` are the world's `Usual`, for the shapes that say nothing: an engine's bake writes its engine's own there. A game that never names `Mixing` pays nothing for it. (`test/mixing.purr` is a game that does all of it.)
- **A shape turned off**: every shape (and each of `Hulls`' and the `Chain`) has `off`. While it's true nothing meets it, no query finds it, what touched it parts from it and what slept on it wakes, whatever its entity's `CollisionFilter` says or is set to meanwhile. The entity's other shapes stay as they are; `CollisionFilter.off` turns all of them off. It weighs nothing while another solid shape of the body is on.
- **`Off`** takes an entity's body out of the world while the entity has it (a sparse tag: `this.Add(Off)`, `this.Remove(Off)`; Unity's bake and lowering add it to an object that is turned off, `SetActive(false)`). While it's out nothing meets it and no query finds it, what touched it stops touching it (`Parted`, and what rested on it wakes), and its `velocity` and `spin` read zero after the step it went out in: a speed or a push written while it's out is gone, as Unity's 2D physics has it, but for one written in the tick that takes its `Off` away, which it has as it's back. Code can still put it somewhere. When it's back it's where its `Body` says, awake and otherwise still, and what it touches starts touching it (`Touched`). On a `Part`, it takes that part's shapes out of the body it's of, which goes on without them, and puts them back as it goes; a shape its game had `off` stays off. An entity that's never off pays nothing for it.
- **`Part`** is a shape on another entity's body: `Spawn(Box { offset = float2(1, 1) }, Part { of = brick });`. The entity has a `Box` or a `Circle` and no `Body`; its shape is on the body of the entity it names from the next step. Destroying the part takes that one shape off, destroying the body's entity takes its parts with it, and a part that names no entity with a body is destroyed. A part can be a sensor.
- **`Touched`** and **`Parted`** are sent to both entities when their bodies start and stop touching, each with the `other`, once for each pair of shapes, and with which shapes they were: `part` and `otherPart`, the body's own entity for a shape on it and the part's entity for a part. A shape with `sensor` stops nothing, and sends them for the shapes that come into it and leave it, static bodies' too; two sensors say nothing of each other. `sensor` says which these are: true when one of the two shapes is a sensor (the other came into it or left it), false when the two bodies touch. When the other entity was destroyed while they touched, `Parted` comes with `default` for it; when only a part was, with the right `other` and `default` for the part.
- **`Hit`** is sent to both entities when their bodies meet faster than `Physics.hitSpeed`: the `other`, the parts, the `point`, the `normal` (from this body into the other) and the `speed` they closed at.
- **Asking the world**: `physics.Raycast(from, to, out hit)`, `physics.Cast(shape, from, angle, to, out hit)` for a `Box` or a `Circle` moved along a way, `physics.Overlap(shape, at, angle, out found)`, and `physics.Inside(sensor, out found)` for who's in an entity's sensors, a body's or a part's. They return whether they found anything; `RayHit` is the `entity`, its `part`, the `point`, the `normal` and the `fraction` of the way. `Raycast` and `Cast` take one `Body` to leave out, last (`ignore: body`). `RaycastAll` and `CastAll` give all hits for game filtering, as described below. They work from the match anywhere in a tick, and from views.
- **`physics.Touching(body, out List<TouchPoint> points)`**: where a body touches others, as the last step left them: each point of each pair of shapes that touch, with the `other`, the `part` and `otherPart` as `Touched` names them, the `point` (midway between the two surfaces), the `normal` (the way this body is pushed there, from the other towards it), the `separation` of the two surfaces (negative where they overlap) and the `impulse` the step pushed them apart with there, in newton seconds over all its substeps. The pairs come in the order of the other's shape and then this body's, by their ids, each pair's points (two at the most) as Box2D has them. A sensor touches nothing. The points of a `Touched` are there to ask for in its handler. Asked for Unity's `Collision2D` contacts (2026-12-06): a game that never asks pays nothing, and each call makes its list again.
- **`Physics`** is the world: `gravity`, `substeps`, and how it's tuned: `contactStiffness`, `contactDamping` and `contactSpeed`, `bounceSpeed`, `hitSpeed`, `sleeping`, `dampFirst`, `keepsSpeed` and `maxSpin`. Each is Box2D's own default, and a change is the next step's. `physics.maxSpin = 40;` is how fast any body may spin, in radians a second. Below 0, as it is unless a game says, is no limit. A body turns an eighth of a turn a tick at most, and with a higher limit than that as far as the limit says, up to a quarter. A 2D body has no limit of its own. With `dampFirst` a body is damped once a step, by `1 - damping * dt` before the step's impulses and gravity are added, as Godot does, and not in each substep; a kinematic one isn't damped then. With `keepsSpeed` a body goes as fast as it did whatever is done to it, as in Godot. Otherwise it's as in Box2D and Unity: a spinning body changes its speed as its center of mass moves (a shape comes, goes or is another size), and one that was off comes back still. A new body always has the speed you spawn it with. A gravity that changes wakes every body.
- An entity that's destroyed takes its body with it.
- **What a Unity project's own 2D physics becomes** (`unity/dev.purrnet.cheetah/Documentation~/physics2d.md`): a `Rigidbody2D` is a `Body` of its Body Type, Gravity Scale, dampings, sleeping mode, Freeze Rotation (`fixedRotation`) and Continuous (`bullet`); a `BoxCollider2D` a `Box`, or a `Polygon` of its corners where it's turned on its body or rounded; a `CircleCollider2D` a `Circle`; a `CapsuleCollider2D` a `Capsule`; a `PolygonCollider2D` the `Polygon`s of up to eight corners Unity cuts it into; an `EdgeCollider2D` a `Segment` for each two points in a row (a `Capsule` with an Edge Radius); a child's collider, a second of a kind on one object, and each piece or segment past the first, a `Part` (`PieceOf` its collider). Each shape has its Physics Material 2D's friction and bounce, or Unity's default friction, 0.4, and the density that weighs the body as Unity weighs it, by auto mass or a set mass. The project's Physics 2D Gravity and Bounce Threshold are `Physics`' as the match starts. Purr adds the package to a Unity project's build by itself.

### What a question sees

The world as its last step left it: a system before the step asks of the last tick's world, which is what it reads in the bodies' components too; a system after it, and a handler, of this tick's; a view of the world it draws, as its last tick left it. What code wrote into a body since isn't in the answer, nor a body or a shape made since: they're the next step's. An entity that was destroyed since isn't met any more (the match says which bodies and parts are gone, and the question leaves them out).

Sensors are skipped by default, and `Overlap` doesn't find them. A ray or a shape that starts in something meets it there, at `fraction` 0 with no normal or unique surface point, and a shape that only touches something where it starts counts as in it: Box2D takes two shapes within about 6 mm of each other for touching, so a crate's own box, cast along the floor it rests on, meets the floor at once. A slightly smaller shape slides.

### All hits and game filtering

```csharp
physics.RaycastAll(from, to, out var hits, ignore: body);
physics.CastAll(Circle { radius = 0.2 }, from, 0, to, out var swept,
    ignore: body, includeSensors: true);
```

`RaycastAll` and `CastAll` return `out List<RayHit>` in increasing `fraction` order, with deterministic shape ties matching the closest-hit methods. Each collider contributes its first hit; separate colliders on one body stay separate, even when `entity` and `part` match. A collider made of several shapes (`PieceOf` on each part but the first, naming the entity of the first) is one collider here and in everything that asks about it. They return whether any hit was found, replacing the output with an empty list otherwise.

`CastAll` accepts the same `Box` or `Circle` and arguments as `Cast`. Both all-hit methods support `ignore: body` (every shape on that body, including parts) and `includeSensors: true` (false by default), independently or together. Iterate the list to select the first hit accepted by game rules, or process all of them. The results are ordinary values that can be saved in match or local state. Rewound `Query` has the same methods and options. Use `Raycast` or `Cast` for just the closest hit; they retain early pruning.

The closest-hit `Raycast` and `Cast` pass sensors by; their overloads with `Body ignore, bool includeSensors` meet them where asked (`physics.Raycast(from, to, out var hit, Body { }, true)`: `Body { }` leaves nothing out), as Unity's 2D queries meet triggers. `Overlap` takes `includeSensors` after `found` the same way, and `physics.OverlapPoint(at, out var found)` gives the bodies with a shape a point is in or on, `includeSensors` after it. A rewound `Query` doesn't take the flag on its closest-hit methods yet.

### The same answer on every machine

Match code acts on the answers, so they have to be the same everywhere, in a world that was stepped here and in one made from its image:

- **Everything a question reads is in the image**: the bodies' places, the shapes, the trees and what's in each sensor. The image is the same bytes on every machine for the same state, and a world made from it answers from those bytes.
- **Nothing depends on the order Box2D comes to things in.** Its trees can be walked in another order in a world that was restored. So the first thing met is the least by how far along the way it is and then by which shape was made first (the shape's slot in Box2D, which is in the image), and Box2D is told to go on looking a hair past the best so far, so that one as near isn't cut off before it's compared. `Overlap` and `Inside` sort what they found by the bodies' slots and give each once.
- **The arithmetic is Box2D's own**, compiled with the engine's flags like its step: no fused multiply-adds, the same on x64, ARM and the web.
- `box2d_answers_what_code_asks` pins a hash of every answer of 150 ticks, the same in debug, release and on the web, asks each tick from a system before the step, one after it and a view, and again of a world that's made from the image to answer.

Systems that ask run on the tick's threads like any others: a question changes nothing of C's world, each thread has its own scratch memory, and finding the world for a stamp (or making it) is behind a lock. What changes the world takes `Physics` to write, so the schedule never has it beside a question.

### Picks

These names and edges may still change:

- **Names**: `Part` and its `of`; `Hit`; `RayHit`; `Raycast`, `Cast`, `Overlap`, `Inside`; `part` and `otherPart` on the events; `Physics.contactStiffness`, `contactDamping`, `contactSpeed`, `bounceSpeed`, `hitSpeed`, `sleeping`; `Body.sleepSpeed`. They're the Box3D package's names wherever both have the thing, as the two were built side by side from one list: `Inside` takes the sensor's entity in both, and the three `contact` fields are spelled as Box3D's.
- **A part that names no body is destroyed**, in the tick that finds it so, with nothing said: an error would stop a match over an entity that went a tick before its part was made.
- **`Inside` takes the entity whose shape the sensor is**, a body's or a part's, and looks in that entity's own sensors: a body's parts are asked one by one. The match keeps which shapes those are (`Physics.sensors`, an entry for each entity that has a sensor), as a function is handed no `World` to look an entity's components up in.
- **Where this package has more than Box3D's:** `Hit` says which parts met (`part`, `otherPart`), and a `Body` has `sleepSpeed`. Body type, gravity scale, dampings, sleep speed, fixed rotation and bullet mode follow later writes in this package too.
- **A body that turns kinematic keeps its `velocity`.**
- **`Hit` goes to both bodies**, each with the normal pointing from itself, and its threshold is the world's alone.
- **Tuning is the world's, but for `sleepSpeed`**, which is a body's. Whether one body may sleep at all, was left out. A shape's fields now follow edits at the next step.

### When its systems run

The package's systems run before the game's, in this order: bodies and shapes that are new are made and what code wrote goes to Box2D, the world steps, bodies' components get where it left them, and the events are sent. So a game's systems read this tick's positions, and what they write is the next step's.

They're one stage, `PhysicsStages.Step`: `Begin`, `Enter`, `Own`, `AttachBoxes`, `AttachCircles`, `AttachPartBoxes`, `AttachPartCircles`, `DropParts`, `Simulate`, then `Leave` and `Report`. A system that has to write into this tick's step says `[Before(PhysicsStages.Step)]`, and runs before all of them:

```csharp
[Before(PhysicsStages.Step)]
system Walk(PlayerInput input, mut Body body, with Player)
{
    body.velocity.x = input.move.x * 4;
}
```

That's the one way. The package's own systems (`Enter`, `Simulate`, `Leave` and the rest) each say where they are in the stage, so nothing a game orders its systems by moves them, and they aren't for a game to name: a system put among them writes after bodies have gone to Box2D and before they come back, and the step's own is written over it. `test/order.purr` is a game that orders its systems each way, with the order that comes of it in `test/order.txt`.

## How it holds a match

Box2D keeps its world in C's memory, outside the match, where rollbacks, joins, host migration and hot reloads don't reach. So after each step the package writes Box2D's whole state into the match, as bytes (`Physics.image`, from Box2D's own snapshot), with a stamp that names it. Before each step, C's world is either at the match's stamp already, or it's made from the image again. Nothing else is needed: a client that predicted wrong, a player who joined, a reloaded build and a new host each find no world at their stamp and get one.

- **Everything that changes Box2D's world goes through the match**, which is why code moves a body by writing its component, and never calls Box2D. The stamp is the stamp before it and everything done to the world since, hashed: Box2D's next state is its last and what's done to it, so the image is never read to name it.
- **The image is in the match's hash**, so it's the same bytes on every machine for the same state, 32-bit web builds and 64-bit desktops alike, whatever their SIMD. Box2D doesn't promise that by itself: `box2d/CHANGES.md` lists the changes that took. `purr_box2d_stack` pins the simulation's hash and every tick's image on each platform.
- **The image is in sections that keep their place**, so what changes of it from tick to tick is what changed in the world, and the match's snapshots share the rest. As Box2D writes it, a contact that starts or ends moves every byte after it.
- **Only what changed of the image is written**, while most of the world is asleep: Box2D says which bodies, shapes and contacts may be other than its last image has them, and the match's list keeps the rest as it is. The image that makes is, byte for byte, the image written whole, which the package's tests compare after every step (`purr_box2d_parts`, and the others with every image checked). `box2d/CHANGES.md` says how Box2D knows.
- **What an image in parts follows** is nearly everything the package does to Box2D: bodies made and destroyed, moved, pushed and woken, shapes made, a part's shape taken off, and gravity and tuning set. So a body that code moves or wakes costs no more than one that the step moved, and what code asks of the world costs nothing, as a question writes nothing. Four things still write a tick's image whole: more than half of the world awake, where it costs no more; a part of the image that outgrows its place or leaves too much of it, as when a stack wakes or falls asleep, which moves the parts after it; a body whose `type` changed, which Box2D moves from one of its sets to another with everything it touched let go; and C's world made again from the match's image, after a rollback or a join, or to answer a question where C had none at the match's stamp.
- **A world at rest isn't stepped.** Nothing awake, nothing written to any body and the gravity and tuning it had: there's no step and no image, and nothing of the match is written. What's left is looking at each body's fields for what code wrote.
- **Whether a body is asleep is told like its place**: `Body` has what the last step left (`stepAsleep`) beside `asleep`, so a write is the two differing, found with no call into Box2D. Asking Box2D whether the body is awake, and comparing, wouldn't do: by the time a body is looked at, the tick may have woken it already (a body that was destroyed beside it, a body before it that code moved), and what Box2D says then would read as code having put it back to sleep. A body's type is told the other way, by asking Box2D once and keeping its answer (below), which holds because only code changes a type: whether a body is awake changes with every step. Both bytes are in the six a `Body` had to spare, so it's as big as it was, and a world where nothing sleeps is the same bytes. Sleeping is done by the step, last (`put_to_sleep` in `bridge.c`), and the bodies Box2D took along are found in that tick alone, by asking of each that was awake and that the step says nothing of.
- **What a sensor has in it is in the image too**, so a world made from one says the same of its sensors after its next step. Box2D writes it with two bytes of every entry that are whatever was in memory: the package's copy writes zeros there (`box2d/CHANGES.md`).
- **A body's type is asked of Box2D, not kept in the match**: `Body` gained no field for it. `Enter` compares what the component says with what Box2D has, which is in the image, so it's right wherever the world came from. Asking each body every tick tripled what `Enter` takes at rest, so each of C's worlds remembers Box2D's answer (`kinds` in `bridge.c`), forgotten when the world is made again.
- **How the world is tuned is in the image**, as its gravity is: the step compares `Physics`' fields with what C's world has and sets the ones that differ, each noted into the stamp. So a game that sets none has the stamps it had.
- **Every shape is made with hit events on**, which is a byte of each shape in the image, and has Box2D keep how fast each contact closed. `Hit`'s threshold is the world's.

## What it costs

Measured on a release build, 2,400 crates in stacks (an image of 2.5 MB), one thread, with the world kept and hashed every tick as a client's is:

| A tick, in milliseconds | Everything moving | One crate pushed | At rest |
|---|---|---|---|
| Box2D's step | 0.30 | 0.01 | 0 |
| Its state into an image | 0.06 | 0.01 | 0 |
| The image into the match, and bodies in and out | 0.15 | 0.04 | 0.02 |
| Keeping and hashing the world | 0.26 | 0.04 | 0.00 |
| Of the image, what changed | 77% | 7% | 0% |

So a tick takes 0.51 ms with everything moving, 0.06 with one crate pushed and 0.018 at rest. Before the image was written as what changed, the same machine took 0.59, 0.21 and 0.018 (fifteen runs of each, old and new in turn, the least of each number; other numbers below are from other days, when the machine was quicker or slower).

- The step runs on the tick's threads (`purr_job_start`, `purr/jobs.h`) once 2,048 bodies are awake (4,096 on the web), and gives the same world on any number of them: 0.45 ms on one thread and 0.27 on twelve, where every crate is awake. The step alone is quicker shared from a few hundred bodies, but a tick whose C shares work out runs its systems on threads too, and a whole tick only comes out ahead from about there. Measured on a machine that was doing other things, a tick on one thread against twelve: 0.53 ms against 0.56 with 1,200 crates, 0.61 against 0.69 with 1,800, 1.04 against 0.93 with 2,400, 2.3 against 1.8 with 4,800, 4.4 against 3.4 with 9,600. On the web (Node, 24 threads): 1.32 against 1.60 with 2,400, 2.6 against 2.75 with 4,800, 5.9 against 5.7 with 9,600. Those are on WebAssembly's SIMD (below), which left less of a step to share out: on the scalar path the web had before they were 1.47 against 1.63, 3.6 against 3.1 and 6.4 against 5.2, so sharing at 4,096 paid there, and is now about even until twice that.
- On the web Box2D solves 4 contacts at a time on WebAssembly's own SIMD, and gives, bit for bit, what its SSE2 code gives on x64 (`box2d/CHANGES.md`: upstream has a path for Emscripten's WebAssembly only, so on Purr's web builds it took its scalar one). The step takes about 0.46 ms there on one thread, where it took 0.6 before, and a tick 1.2 where it took 1.3 (measured under Node, the least of seven runs of each in turn; in headless Chrome, the step went from 0.61 ms to 0.47). That's a quarter, not the half that four at a time sounds like: clang had already made SIMD of most of the scalar path by itself, as its wide float is a struct of four floats, so what the path adds is what clang missed (warm starting, bodies gathered and scattered a lane at a time, masks as numbers, and the face search of two polygons).
- Shared out over the 24 threads a page gets on a machine of 12 cores, one for each thread its cores run, the step takes about 0.6 ms on either path, and a tick of 2,400 crates 1.6 against 1.3 on one thread (under Node), which is why a page shares a step out later than a desktop does. On the scalar path, 12 threads were quicker than 24 (a tick 1.2, whose step took 0.34): Box2D's solver gains nothing from a core's second thread. Box2D's workers wait for each stage of a step in a loop, which on the web holds a processor for as long as it goes on, so one that has waited long sleeps there until the next stage (`box2d/CHANGES.md`): before that, the same step took 1.3 to 2.2 ms on those 24 threads, and 4.3 on a machine with four other busy threads, where it now takes 0.57.
- The image is every body, shape and contact, about a kilobyte a body, whatever is awake. While no more than half of the world is awake, Box2D says what may have changed of its last image, and only that is written, each part at its place in the match's list, which keeps the rest (`out List<byte>`, `purr_list_out_keep` and `purr_list_out_part`, `purr/list.h`). With one crate pushed among 2,400, about 30 KB of the 2.5 MB is copied, and 250 KB more is compared where it is in Box2D's memory: its trees, which the step's workers write without saying where. The image took 0.12 ms to write and takes 0.007, and putting it into the match, with the bodies in and out, took 0.08 and takes 0.04.
- With more than half of the world awake, Box2D writes all of it, straight into memory the match's list is then compared with, chunk by chunk, so only what changed is copied and hashed. That's quicker than it was too, 0.06 ms where it took 0.14: the bodies and the shapes go as their bytes in one run, where Box2D copies each by itself, and the islands are written into room asked for once.
- So what the package adds to the step goes by what's awake, as the step does, while most of the world sleeps: but for Box2D's trees, compared, and for looking at each body for what code wrote. With most of it awake it goes by how big the world is, and it's memory moved, not arithmetic: the image written, compared with the last one, what changed of it copied into the match and hashed, and each body's place read back into its component.
- With one crate pushed, 13 images of 240 are still written whole: a stack wakes or falls asleep, the image's part for what's awake or for what sleeps outgrows its place or leaves too much of it, and the parts after it move, which is all of the image again.
- An image in parts pays until about two thirds of the world is awake, measured with stacks kept awake a share at a time (a tick beside the step: 0.08 to 0.11 ms against 0.3 to 0.45 with a twentieth awake, 0.2 to 0.3 against 0.4 to 0.5 with two fifths, and the same from three quarters). The rule is one half, as the Box3D package's is: past it the image is written whole, as it always was.
- Where nearly everything is awake nearly all the time, little changes: in Towers, where every brick is loose and a brick that lands wakes its whole tower, 84 of 300 images are in parts late in a round, and 2 of 150 while the towers come down. A tick there went from 0.075 ms to 0.073, and from 0.108 to 0.101 coming down, and ten ticks run again after a wrong guess from 0.85 to 0.84.
- On the web (under Node), a tick went from 1.25 ms to 1.02 with everything moving and from 0.90 to 0.17 with one crate pushed, where putting the image into the match, with the bodies in and out, took 0.67 of it and takes 0.14.
- Bodies go in and out through two systems written in C (`extern system`, `purr/rows.h`), which read and write the bodies' fields as the arrays the match keeps them in. Every body is looked at every tick, and a system written in Purr copies each one out to look at it. With every crate moving, reading the 2,400 back took 0.17 ms that way (a call, a copy and a `world.Set` for each) and takes 0.015: Box2D says which bodies it moved and where they are, and those are written, 12 fields of a body's 22. Finding what code wrote took 0.034 ms and takes 0.015, or 0.006 at rest, where it took 0.024. Giving new bodies their entities stayed in Purr, as the match keeps that in a map: it asks C of each body whether it's new, and takes 0.009 to 0.012. A tick went from 0.75 ms to 0.61 with everything moving, from 0.26 to 0.21 with one crate pushed, and from 0.031 to 0.017 at rest (seven runs of each, old and new in turn, on a machine that was building other things meanwhile: the runs agree to within a tenth).
- Making C's world from an image, which a rollback does once, takes about half a millisecond. The first question asked where C has no world at the match's stamp does the same: the tick after a rollback, or a view of a world that isn't the last one stepped. For a world of 17 KB it's 0.008 ms.
- A question costs what Box2D's query does: 23 of them, rays, casts, overlaps and sensors, asked by a frame's views of a small world take 0.011 ms.
- What parts, types, hits and tuning added to a tick of these 2,400 crates, old and new in turn, the least of seven runs each: 0.601 ms to 0.611 with everything moving, 0.213 to 0.214 with one crate pushed, 0.017 to 0.018 at rest (of which `Enter`, 0.006 to 0.008: it looks at each body's type too).
- Compiling Box2D takes about 6 seconds once (9 optimized), and adds about 350 KB to a game.

## Joints

A joint is an entity with `Joint` and exactly one settings component. It names
two different entities with `Body`; anchors and frame angles are local to each
body's origin. Distances are meters, angles are radians, forces are newtons and
torques are newton meters.

```csharp
var ceiling = Spawn(Body { type = BodyType.Static, position = float2(0, 5) });
var weight = Spawn(Body { position = float2(0, 4) }, Box);
Spawn(Joint { a = ceiling, b = weight, anchorA = float2(0, -1) },
      RevoluteJoint { enableMotor = true, motorSpeed = 2, maxMotorTorque = 10 });
```

The package exposes every joint type in its vendored Box2D:

- `DistanceJoint`: fixed distance, or a spring with length limits and a linear motor.
- `RevoluteJoint`: a hinge, with angular spring, limits and motor.
- `PrismaticJoint`: a slider along frame A's local x-axis, with spring, limits and motor.
- `WheelJoint`: sliding suspension along frame A's x-axis and an angular motor.
- `WeldJoint`: fixes both local frames, with optional linear and angular softness.
- `MotorJoint`: drives relative linear/angular velocity or local-frame position with bounded forces.
- `MoverJoint`: drives linear velocity with independent x/y force limits.
- `PogoJoint`: a linear suspension along `normal`, with tension/compression limits.
- `FilterJoint`: prevents the two bodies colliding without constraining movement.

Write the settings component to change a joint at the next step. `Joint.enabled`
turns its native constraint off and on; `collideConnected` allows collisions
between constrained bodies (a filter joint always prevents them). `Joint.force`
and `torque` contain the last step's reaction load. Removing `Joint`, destroying
its entity, or removing either body removes the constraint. A joint with missing
bodies, the same body twice, an invalid settings count, or invalid numeric
settings is destroyed. Disabled joints retain their entity and settings.
Numeric settings must be finite and within ±1e12, with nonnegative stiffness,
damping and force/torque magnitudes and ordered limits. Revolute limits clamp to
±0.99π. `PogoJoint.normal` must be a unit vector.

Motor, spring and limit changes retain the native joint and its warm-start state.
Changing a Pogo's normal, force bounds or initial impulse/velocity recreates that
constraint because this Box2D has no setters for those fields. Rebinding bodies
or replacing the settings type also recreates it. Joints, their loads and all
native solver state survive snapshots, packing, rollback and joins.

## Additional shapes and live edits

`Capsule` has local endpoints `a`, `b` and a `radius`. `Polygon.points` supplies
three to eight local vertices; the package computes their convex hull, with an
optional rounded `radius`. `Segment` has local endpoints `a` and `b` and is
two-sided. These shapes have the same `friction`, `bounce` and `sensor` settings
as the original shapes; capsules and polygons also have `density`.

`Chain.points` supplies an open path (at least two points) or a closed path
(`loop = true`, at least three). Chains are one-sided: the front is to the right
of each directed edge. Open endpoints use extrapolated ghost vertices. They
belong to static or kinematic bodies, have `friction` and `bounce`, and cannot be
sensors. Neighboring points must be more than 5 mm apart. The final point of a
loop is distinct from its first. Self-intersections are the game's responsibility.

Every shape works on a body's own entity or on a `Part`. Geometry, materials,
sensor status and collision filters follow later writes. An edited fixture is
rebuilt, updates the body's mass and can generate new contact begin/end events.
Removing a shape component removes that fixture. Removing `Body` removes its
native body and constraints while retaining the entity; adding a body again
reattaches its shapes. Removing `Part` detaches its shapes, and changing `of`
reattaches them to the new body. A part whose owner has no body is destroyed.

Invalid geometry produces no fixture or query result. Coordinates, radii and
material values must be finite and within ±1e6; sizes/radii must be positive
(a polygon's rounding radius may be zero), density/friction/bounce nonnegative,
and polygons must form a nondegenerate hull. Repairing a shape attaches it again.

`Cast`, `CastAll` and `Overlap` accept `Capsule`, `Polygon` and `Segment` too,
including ignore-body and sensor options where applicable. Chains are query
targets, rather than shapes to sweep. Current and rewound queries use the same
shape geometry, including polygon surfaces and one-sided chain rays.

## Collision and query filters

An optional `CollisionFilter` applies to every shape on that entity, including a
part's shapes. `category` defaults to 1, `mask` to -1 (all 64 bits) and `group` to
0. Two shapes collide when each category intersects the other's mask. Equal
nonzero groups override masks: positive groups collide and negative groups do
not. Sensors never report other sensors. Filter edits apply at the next step.
A part with the tag `FiltersAsBody` is given its body's filter at each step, but for `off`,
so a change of the body's is every such part's.
`off` turns the entity's shapes off whatever the rest says: they meet nothing, no
current or rewound query finds them, their touches end and a sleeping body wakes,
until it is false again; meanwhile a change of `category` or `mask` keeps them
off. The shapes keep their density, so the body's mass and center stay. Unity's
`Collider2D.enabled` in simulated code is this field.

All current and rewound rays, casts and overlaps accept a trailing optional
`QueryFilter filter`, with the same `category` and `mask` defaults. One of every
category (`category = -1`) asks nothing of a shape's own mask, and finds one
whose mask is empty. Query filters
use both masks and ignore collision groups. For example:

```csharp
physics.Raycast(from, to, out var hit, filter: QueryFilter { mask = 4 });
physics.CastAll(Capsule, from, 0, to, out var hits,
                includeSensors: true, filter: QueryFilter { mask = 4 });
```

`Inside` reports the sensor's actual visitors and therefore follows collision
filtering; detached contexts retain the filter values captured at their endpoint.

## One-way platforms

`OneWay` makes an entity's shapes solid from one side:

```csharp
Spawn(Body { type = BodyType.Static, position = float2(0, 3) }, Box { size = float2(4, 0.5) }, OneWay { });
```

They meet another shape only from within `arc` (radians, a half turn by default)
about their up: the body's up, turned `angle` counterclockwise. A touch that
begins from outside the arc is let through until the two part, so a body jumps
up through the platform and lands on it, and one that stops inside it falls
back through. An `arc` of a whole turn meets from everywhere, and 0 from
nowhere. Within `sideArc` (radians) about its left and its right,
`sideFriction = false` takes a touch's friction away and `sideBounce = false`
its bounce, so a body pressed into its side slides down it. A part takes a
`OneWay` of its own. What a touch is let through is in the world's image, so a
rollback in the middle of a pass plays it again the same. Unity's
`PlatformEffector2D` is this component.

- Rays and casts meet a platform from anywhere, unless their `QueryFilter` has
  `oneWay = true`: then they go through it from where bodies do, and through one
  they start in. A character moved by casts sets it. Overlaps and a rewound
  `Query` don't ask.
- A touch let through has no points, so it sends no `Touched`.
- Shapes given a `OneWay` while they touch something are one-way from that
  touch's end.
- Taking the `OneWay` away leaves the shapes one-way until they're made again:
  set `arc` to a whole turn in its place.

## A character that runs along the ground

`CharacterController`, beside a kinematic `Body`, its shapes and a `Target`, runs
where `SimpleMove(character, speed)` says each tick, in meters a second along the
ground, right above 0. It's Unity's `PurrCharacterController2D`.

- It follows ground that turns under it by up to `slopeLimit` at a time, so one
  faster than `stickSpeed` goes up walls and around loops. Ground that turns more
  sharply sends it into the air, and ground that rises more steeply is a wall.
- Off the ground it falls by the world's gravity times `gravityScale`. Adding to
  `velocity` along `groundNormal` is a jump.
- `layerMask` is what it meets, of what its `CollisionFilter` meets. A loop's two
  halves are on two layers, switched at its top.
- `isGrounded`, `groundNormal` and `groundSpeed` are as the last step left them.
- The body turns with the ground, unless it's `fixedRotation`.
- It doesn't push bodies, and what it stands on doesn't carry it.

## A body sent to a place

`Target` sends a body somewhere over the next step, as Unity's 2D `MovePosition`
and `MoveRotation` do:

```csharp
target.position = body.position + float2(0.05, 0);
target.moves = true;   // and `angle` with `turns = true` to turn it
```

Set before the step, it's taken in that tick's step; set after, in the next.
The body, kinematic or dynamic, is given the speeds that take it there (its
place's way, and its turn about its centre) and gets back the ones it had once
the step has taken it. A kinematic body is put there exactly, carrying what
rides it and pushing what's in its way; a dynamic one is where the step took
it. The flags are cleared after the step. A body with no `Target` pays nothing.

## Where a body's weight is centered

`Physics.LocalCenterOf(body)` is where Box2D centers a body's weight, in its own
frame (its shapes', each weighed by its area and density), and
`Physics.CenterOf(body)` the same in the world, as Unity's 2D `centerOfMass`
and `worldCenterOfMass` read it. Each is of the world the last step left, as a
query is; a body made this tick, or kinematic, or static, is centered at its
place. A push at a point is a push at the center and the turn it makes about it:

```csharp
float2 arm = point - physics.CenterOf(body);
body.impulse += push;
body.turn += arm.x * push.y - arm.y * push.x;
```

Nothing is kept for it, so a body never asked pays nothing.

## What touches a collider or a body

`physics.Touches(collider, out List<Touch> touches)` is what touches an
entity's own shapes (not its parts'), as the last step left them, and
`physics.Touches(body, out ...)` what touches any of a body's: each other shape
once, by its handle, with the other's body's entity (`other`), which of the
asked shapes touches it (`part`), which of the other's (`otherPart`), that
shape's category bits (`layers`) and whether one of the two is a sensor the
other is in (`sensor`). Unlike `Touching`, a sensor touches what is in it, and
what is in it touches the sensor, as Unity's 2D `IsTouching`,
`IsTouchingLayers` and `GetContacts` of colliders count a trigger's; a sensor
never has another sensor in it. `physics.Touching(collider, out points)` is
`Touching`'s points of an entity's own shapes. The ground check:

```csharp
bool grounded = false;
if (physics.Touches(body, out var touches))
    foreach (var touch in touches)
        grounded = grounded || (touch.layers & groundBits) != 0 && !touch.sensor;
```

Nothing is kept for them: each is worked out when it's asked, so a game that
never asks pays nothing.

## Points and distances

`physics.Contains(collider, point)` is whether a point is in an entity's own
shapes or on an edge, and `physics.Contains(body, point)` in any of a body's,
with no skin. `physics.ClosestPoint(collider or body, point, skin)` is the point
of them nearest it, or the point itself where it's in one.
`physics.Distance(a, b, skin)` is how far two entities' own shapes are (or a
body's, from an entity's): a `Separation` with `distance` between the nearest
points, less than nothing by how deep they overlap (`overlapped`), `pointA` on
the first and `pointB` on the second, the `normal` from pointB to pointA, and
`valid` false where either has no shape on a body yet. `skin` grows polygons and
segments, as Unity's 2D grows them by its Default Contact Offset (0.01), and
leaves circles and capsules as they are; nothing by default. These, and
`Overlaps` and `CastAll` of a collider or a body, skip a disabled shape (`off`). Each asks the
world as the last step left it, and nothing is kept for them;
`physics.Distance(body, at, angle, b, skin)` has the body where code put it since.

```csharp
var gap = physics.Distance(feet, ground);
bool nearGround = gap.valid && gap.distance < 0.1;
```

## Casts of a collider

`physics.CastAll(collider, way, out hits)` moves an entity's own shapes along
`way` from where they are and gives every collider they meet, nearest first,
each hit's `fraction` of `way`; its body's other shapes are passed over unless
`siblings` is true, and sensors are met where `includeSensors` is.
`physics.CastAll(body, way, out hits)` does the same of every shape a body has,
passing over its own. A cast stops Box2D's slop (5 mm) short of a face, and its
point is the middle of where the faces meet. `physics.RaycastAll(collider, way,
out hits)` is a ray from the middle of the entity's own shapes' bounds
(`physics.MiddleOf(collider)`) that passes over those shapes alone.
`physics.PlaceOf(collider or body)` is where the body is, which a cast moves its
shapes from. Each asks the world as the last step left it, and nothing is kept
for them.

```csharp
physics.CastAll(feet, float2(0, -0.1), out var below);
bool landing = below.count > 0;
```

## Remaining limits

- `Touched` and `Parted` don't say which of an entity's own `Box` and `Circle` it was, and a parting from an entity that was destroyed doesn't say which entity: that would take keeping whose each body was for a tick after it's gone.

## Rewinding queries

`physics.Raycast(...)`, `physics.Cast(...)`, `physics.Overlap(...)` and `physics.Inside(...)` query current geometry. To validate a shot against confirmed presentation, prepare a separate context once:

```csharp
settings { maxRewind = 0.25; } // Seconds; 0 (the default) disables history

// On players or moving geometry that should rewind:
// Spawn(Body { rewind = true }, ...);

system Fire(Controls controls, Body body, Physics physics)
{
    if (!controls.fire.down) return;
    // Validate weapon, origin, aim and firing cadence from match state first.
    if (!physics.Rewind(controls.viewTime, out var query)) return;
    if (query.Raycast(body.position, controls.aim, out var hit, body))
    {
        // Validate the hit entity is still alive, then apply the game's damage.
        ...
    }
}
```

The context has every current query form, including `RaycastAll`, every `CastAll` shape, overlaps, sensor `Inside` queries and ignore-body overloads. All-hit methods also accept `includeSensors: true`. It is detached geometry: preparing and querying it moves no live body, changes no contacts and sends no events. Query output is temporary unless the game saves it.

`Body.rewind` opts the entire body and its parts in. Their poses interpolate between retained physics steps, with `Snap()` preventing interpolation across a teleport. Shape geometry and membership use the upper endpoint. Non-opted bodies remain current, so a wall still blocks a rewound player. A moving door can opt in too. Despawned historical shapes can be hit; their entity handles retain their generations, and the game must check that a damage target is still alive. A newly spawned opted-in body has no shape in an older frame. An existing body that opts out uses its current geometry.

`Rewind` returns false for disabled history, invalid, stale or future times, or an unavailable endpoint. The output then contains no queryable geometry. No time is clamped and no current-world fallback is substituted. History begins after the first completed physics step and follows the same snapshot, rollback and serialization path as the match. Geometry is that of the physics step, as with current queries; write movement before `PhysicsStages.Step` when presentation and collider poses should agree.

The server validates the input timestamp, but the game remains responsible for authoritative shot validation. It must never accept a client-supplied collider pose, origin or hit just because the timestamp passed validation.
