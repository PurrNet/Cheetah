<!-- Written by the framework's docs tool from its shared page physics2d.md: edit that page and write it again, not this file. -->

# 2D physics

A 2D game's match has a 2D physics of its own (the Box2D package): bodies that move in x and y and turn about z,
the same on every machine, rolled back and replayed with the match, and checked every tick. Bodies, colliders,
queries, touches, joints and layers are what they are in [3D physics](physics.md), with 2D's shapes: boxes, circles,
capsules, polygons and edges. This page says what 2D has of its own.

You put a `Physics2D.Body` and its colliders on an entity with `defineEntity`, as in 3D; a game has `Physics2D` or
`Physics3D`, not both. Distances are meters, y up,
and gravity is `Physics2D.gravity` (`(0, -10)` by default). `@purrnet/three` shows a 2D body at `(x, y, 0)`, turned
about z, and `@purrnet/pixi` and `@purrnet/phaser` show it in pixels.

## Count in pixels

A game made with Phaser or PixiJS can count as its page does, in pixels with y down. Turn it on for the whole game in
`vite.config.ts`:

```ts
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

## Bodies and colliders

```ts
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

## One-way platforms

A one-way platform lets a body jump up through it from below and stands it on top. One that stops inside it falls
back through. What a touch was let through is part of the match, so a rollback in the middle of a jump plays it again
the same, and the platform moves and turns with its body.

## Joints

`Physics2D.distanceJoint`, `hingeJoint`, `sliderJoint`, `fixedJoint`, `wheelJoint` and `motorJoint` join two entities
in simulated code, and `Physics2D.ignoreCollision(a, b)` keeps two bodies from touching. Each takes `anchorA`,
`anchorB`, `angleA`, `angleB`, `collideConnected` and `enabled`, and its own limits, springs (`hertz`, `dampingRatio`)
and motor:

```ts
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

## Queries

```ts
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

`Physics2D.raycast`, `raycastAll`, `cast`, `castAll`, `overlap` and `inside` are 3D's, with `Vec2`s; a cast's options
add its `angle` and `skin`, and an overlap's its `angle`. `raycastAll` and `castAll` give each collider once, where it's
met first, a `ChainCollider` or a `TilemapCollider` too. `Physics2D.overlapPoint(at)` gives every entity whose body
holds the point. `Physics2D.sweep(body, way)` and `sweepAll` say what a body would meet going along `way`
([What a body would meet](physics.md#what-a-body-would-meet)); their options are 3D's, with an `angle` for the rotation.

## Layers

A body's `layer`, `mask` and `group` are 3D's ([Layers](physics.md)), and so is a collider's `enabled`, which turns that
one collider off and on as the match runs ([A collider turned off](physics.md)). Its `size`, `radius` and `offset`, a
capsule's or a segment's `a` and `b`, and a polygon's `points` are set as it runs too ([A collider's size](physics.md)). A `TilemapCollider`'s turns
all of its tiles off and on at once. `Physics2D.ignoreCollision(a, b)` keeps two
bodies from touching (Joints, above).

## Touches

```ts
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

`@on(Physics2D.Touched)` and `@on(Physics2D.Parted)` give `other`, `part`, `otherPart` and `trigger`, and
`@on(Physics2D.Hit)` gives `other`, `part`, `otherPart`, `point`, `normal` and `speed`, as in 3D. They come once for
each pair of colliders. A `ChainCollider` or a `TilemapCollider` is one collider, whichever of its segments or tiles is
touched.

## Hitting what a player saw

As in [3D](physics.md): keep a history of the bodies that can be shot, and cast the shot in the world as its owner saw
it. Bodies with no history stay solid, so a shot can't pass through walls.

```ts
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

`purr({ maxRewind: 0.5 })` in your Vite config; give each body that can be shot `rewind: true`, and pass `rewind:
true` to the query.
