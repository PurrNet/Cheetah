<!-- Written by the framework's docs tool from its shared page physics.md: edit that page and write it again, not this file. -->

# Physics

The match has a 3D physics of its own (the Box3D package): bodies that fall, collide, slide and are held by joints,
the same on every machine, rolled back and replayed with the match, and checked every tick. You make its bodies and
colliders with your engine's own tools, and your simulated code pushes them, asks the world what is where, and hears
what touched what. 2D games have [2D physics](physics2d.md).

You put a body and its colliders on an entity with `defineEntity`, beside the entity's state (a class that extends `Simulated`),
and spawn it from simulated code. `@purrnet/three` moves the entity's model from its body every frame.

## Bodies and colliders

A body is **dynamic** (gravity and pushes move it), **kinematic** (only your code moves it, and it can push
dynamic bodies) or **static** (scenery: never moves). Its colliders (boxes, spheres, capsules, convex hulls, and for scenery
triangle meshes and height maps) give it its shape and, from their volume, how it turns. A collider can be a
**trigger**: bodies pass through it and it hears what comes in and goes out. Simulated code pushes a body by an
impulse, a force or a torque, or sets its speed.

```ts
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

A body's speed and place are the match's like any field: a snapshot, a rollback and a player who joins later have them.
Move a body by its own members (its place, its speed, a push), not by the object's transform, which the physics writes
from the body after each step.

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

```ts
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

```ts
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

## Joints

A joint holds two bodies to each other, or a body to the world: a weld, a hinge, a slider, a ball joint, a spring, a
rope. Its anchors are where the scene has them as the game starts, and its angles count from there, and it says
whether the two bodies it joins touch each other. A joint can **break** past
a force or a torque: the step it breaks in holds, the next holds nothing, and it is heard, on every machine, in the
tick it breaks.

Both bodies it joined hear it, each with the other, and with the force and torque it was itself held by.

```ts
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

`Physics3D.distanceJoint`, `hingeJoint`, `sliderJoint`, `ballJoint`, `fixedJoint` and `wheelJoint` join two entities
(or an entity's body and a static one) in simulated code, and `Physics3D.ignoreCollision(a, b)` keeps two bodies from
touching. Each takes `anchorA` and `anchorB` (in each body's own space), `rotationA`, `rotationB`, `collideConnected`,
`breakForce` and `breakTorque` (0, the default, never breaks), and its own limits, springs (`hertz`, `dampingRatio`)
and motor (`enableMotor`, `motorSpeed`, `maxMotorTorque` or `maxMotorForce`). Angles are in radians.

## Queries

Simulated code asks the match's physics what is where: a ray, a cast of a shape along a way, an overlap of a shape at
a place. A query answers from the world as the last physics step left it, the same on every machine. Ask in simulated
code: what a plain script asks is this machine's own.

```ts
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

`Physics3D.raycast(from, to)` gives the first hit or `null`, `raycastAll` every hit nearest first, `cast(shape, from,
to)` and `castAll` sweep a `BoxCollider`, `SphereCollider` or `CapsuleCollider` along the way, `overlap(shape, at)`
gives every entity whose body the shape overlaps, and `inside(sensor)` every entity in a trigger's shapes now. A hit has
its `entity`, the `part` it met (a second collider's), `point`, `normal` and `fraction` of the way. Each takes `{
ignore, includeSensors, mask }`: `ignore: this` passes the asking entity's own body. Ask in a method after the physics
step (`@after(Stages.Physics)`) to read what this tick's step made.

### What a body would meet

Ask what an object's own body would meet if it went some way: every collider it has is moved along, turned as it is
now, and nothing in the match moves. What the body already overlaps or touches as it starts is passed by, so a body
resting on a floor can ask along it.

`Physics3D.sweep(body, way)` gives the first hit or `null`, and `sweepAll` every hit nearest first. `way` is the
whole way, its length too:

```ts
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

## Layers

Each collider is on a layer and meets the layers it is set to meet; a query meets the layers its mask has. Your code
can move a body to another layer as the game runs.

```ts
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

A body's `layer` is its bits (`1`, unless you say), and its `mask` the layers it meets (`-1`, the default, meets every
layer); two bodies meet where each one's mask has the other's layer. A query's `mask` says which layers it meets.
Simulated code reads and sets them as the match runs (`body.layer = 2`), for every collider of the body.

## A collider turned off

**`collider.enabled`**, read and set in simulated code, of any collider: the entity's own, asked for by its type or its
name, and another entity's. Off, nothing meets it and no query finds it; on again, it meets what its body's layer meets.
It changes in the step of the tick that sets it. Each collider has a switch of its own.

```ts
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

```ts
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

## Touches

The match reports when two colliders start and stop touching. A trigger's touch is marked as a trigger's. A touch is heard in simulated
code, which may change the match; a method marked `@on(T) @local` hears it on this machine, for a sound or a spark.

```ts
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

`@on(Physics3D.Touched)` and `@on(Physics3D.Parted)` give `other` (the entity touched, or `null`), `part` and
`otherPart` (the colliders, where a body has several), and `trigger`. `@on(Physics3D.Hit)` gives
`other`, `point`, `normal` and `speed`, for a meeting faster than `Physics3D.hitSpeed` (1 m/s by default). A `static`
handler with a part as a parameter (`static hit(e: Physics3D.Touched, crate: CrateState)`) hears the touches of every
entity that has it.

## A character

A character is a capsule your code walks: it climbs ground up to a slope limit and steps up to a step height, slides
along what it meets, and says whether it stands on the ground. It can block a dynamic body.

```ts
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

Put a `Physics3D.CharacterController` on the entity in place of a body; it is a kinematic capsule. Its `radius`,
`height`, `offset`, `slopeLimit` (degrees), `stepOffset`, `skinWidth`, `minMoveDistance`, `enabled` and
`detectCollisions` are set in `defineEntity` and read and set in simulated code. `controller.move(motion)` moves it by
`motion` meters at the call and returns its collision flags (1 sides, 2 above, 4 below); `simpleMove(speed)` moves it
at `speed` meters a second with gravity and returns whether it is on the ground. In the air it keeps the speed it was last
given on the ground. `isGrounded`, `velocity` and `collisionFlags` read what its last move left. Off (`enabled` false), a
move does nothing and nothing meets it; `detectCollisions` false lets bodies through while its own moves still meet them.

## Hitting what a player saw

A player aims at where the others were a moment ago, because of the network's delay. To check a shot against that
moment, keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw it. Bodies with
no history (walls, the floor) stay solid, so a shot can't pass through them.

1. Set how far back the history goes, in seconds (below).
2. Mark the bodies that can be shot as rewound.
3. In the shooter's simulated code, ask for the world at its owner's view time and cast there. It is none where that
   is longer ago than the history keeps.

```ts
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

`purr({ maxRewind: 0.5 })` in your Vite config keeps half a second. Give each body that can be shot `rewind: true`, and
pass `rewind: true` to `raycast`, `raycastAll`, `cast`, `castAll` or `overlap`.
