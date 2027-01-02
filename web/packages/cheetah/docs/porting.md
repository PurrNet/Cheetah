<!-- Written by the framework's docs tool from its shared page porting.md: edit that page and write it again, not this file. -->

# Making your scripts simulated

Your page already has its game in classes with an `update(dt)`, called from `requestAnimationFrame`, a Three.js loop or a Phaser
scene. `purr port` makes those classes part of the match. It shows every change before it writes anything, and lists what it
left for you.

## Make your classes simulated

In your project's folder, with `@purrnet/vite` installed:

```
purr port src/player.ts          # shows the changes, writes nothing
purr port src                    # every class in the folder and under it
purr port --write src            # writes them
```

It ends with 0 when there is nothing to do, 3 when it ported everything, 4 when something is left for you, 1 when a file
couldn't be written, and 2 for a mistake in the command. `--json` gives the same as data.

This class:

```ts
export class Ship {
    fuel = 100;
    height = 0;
    speed = 0;

    update(dt: number) {
        if (this.fuel > 0) {
            this.fuel -= 10 * dt;
            this.speed += 4 * dt;
        }
        this.speed -= 2 * dt;
        this.height = Math.max(0, this.height + this.speed * dt);
    }
}
```

becomes this one:

```ts
import { Match, simulate, Simulated } from "@purrnet/cheetah";

export class Ship extends Simulated {
    fuel = 100;
    height = 0;
    speed = 0;

    @simulate update() {
        const dt = Match.deltaTime;
        if (this.fuel > 0) {
            this.fuel -= 10 * dt;
            this.speed += 4 * dt;
        }
        this.speed -= 2 * dt;
        this.height = Math.max(0, this.height + this.speed * dt);
    }
}
```

### What it does

- **The class.** A class with an `update`, `tick` or `fixedUpdate` method extends `Simulated`. Classes that extend one another
  are changed together.
- **The tick.** The method is marked `@simulate`, and `dt` is read from the match. Your page's own call says in what unit: a
  Three.js clock gives seconds, so `dt` is `Match.deltaTime`. Phaser and `requestAnimationFrame` give milliseconds, so it is
  `Match.deltaTime * 1000`. PixiJS's `deltaTime` counts frames, so it is `Match.deltaTime * 60`. Where nothing says which, the
  parameter stays and is listed for you.
- **Names.** `Simulated` has an `alive` already, so your class's own `alive` becomes `isAlive` in the whole project.
- **Types**, where the values say which: `hp: any = 10` becomes `hp: i32 = 10`, and `target!: string` becomes `target?: string`
  where your code asks whether it's `undefined`.
- **Lines that only draw**, like `this.mesh.visible = false`, `this.label.setText("Hit")` or `this.hitSound.play()`. They go in
  `View(() => ...)` where they stand, so they run once for each player ([Views](views.md)). A line that moves, turns or sizes a
  mesh or a sprite stays and is listed for you, as that can be where the thing is in the match. So does a line that changes what
  your simulated code reads, like `if (this.mesh.visible)`.

A file it can't read whole is never changed, and running it again changes nothing.

### Classes that extend a Phaser object

The match can't hold a picture, so `class Buoy extends Phaser.GameObjects.Image` becomes a class of the match, with its picture
in a field called `sprite`:

```ts
export class Buoy extends Simulated {
    sprite: Phaser.GameObjects.Image | null = null;

    constructor(x: number, y: number) {
        super();
        this.position = new Vec3(x, y, 0);
    }

    @simulate update() {
        this.position = this.position.add(new Vec3(2, 0, 0)); // was this.x += 2
    }
}

/** Makes what shows a Buoy. */
export function buoySprite(scene: Phaser.Scene, buoy: Buoy) {
    buoy.sprite = scene.add.image(0, 0, "buoy");
    return buoy.sprite;
}
```

- **Where it is, its turn and its size** are the match's. **How it looks** stays Phaser's: `this.setTint(0xff0000)` is
  `this.sprite?.setTint(0xff0000)`, in a View. Whether it shows (`this.setVisible(false)`) is a field called `visible`, which a
  `@view` method shows, so a player who joins later sees it too.
- **Show it in your scene**: `sim.models(Buoy, buoy => buoySprite(this, buoy))`.
- **Places stay in pixels** with `purr({ pixels: true })` in `vite.config.ts` ([Count in pixels](physics2d.md#count-in-pixels)).
- **What only one machine has** is listed for you with what to write instead, like the picture's size, the canvas's size, a
  timer of the scene, a tween that moves the object, or a group.

A class that extends a Three.js object stays whole.

### Classes with an Arcade body

A class that moves by its Arcade body, like `this.setVelocityX(120)`, gets a body of the match and a collider. They are in a
`defineEntity` under the class:

```ts
export class Crab extends Simulated {
    sprite: Phaser.GameObjects.Image | null = null;
    private speed = 120;

    @simulate update(body: Physics2D.Body) {
        body.velocity = new Vec2(this.speed, body.velocity.y); // was this.setVelocityX(this.speed)
    }
}

/** A Crab with its body. */
export const CrabEntity = defineEntity({
    crab: Crab,
    body: new Physics2D.Body({ gravityScale: 0, fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(24, 14), friction: 0 }),
});
```

- **Its constructor stays as it is**, and `new Crab(1200, 60)` in simulated code creates it with its body
  ([A class with a body](spawning.md#a-class-with-a-body)).
- **Only the picture turns**, as in Phaser. `this.rotation += 0.1` is `this.turn += 0.1`, which a `@view` method shows. The body stays
  upright.
- **Boxes bump into each other a little differently** than in Phaser. Play it once.
- **What it bumps into needs a body too.** A class that your scene's `collider` or `overlap` names beside it, like a star to collect,
  gets one the same way, even with no `update`. A tile layer becomes a `Physics2D.TilemapCollider`, and a picture that stays
  Phaser's gets a static `Physics2D.Body`.
- **What touches what** is heard in the class, not in the scene: `@on(Physics2D.Touched)` in place of the function you gave
  `collider` or `overlap` ([Touches](physics2d.md#touches)).
- **What no `collider` of your scene names** goes through each other, as before: the two bodies get a `layer` and a `mask`. Two
  that go through each other don't hear `Physics2D.Touched`. Ask [`Physics2D.overlap`](physics2d.md#queries) instead.
- **`blocked` and `touching`** are not in the match. At the next `update`, `body.velocity.x` is 0 when a wall stopped it.

A class whose body has drag, acceleration or another setting the match's body doesn't have stays whole. The list names its first
such line and what to write instead. Change it and run `purr port` again.

### What stays as it is

- A class whose `update` another class of the match calls, like a player's weapon. The match holds it as a plain class.
- In a folder, a class that shows things: one that holds a camera, a renderer or a part of the page, runs the page's frames, or is
  called `Hud`, `Menu` or the like. Name its file to port it anyway.

### What it leaves for you

- **Your page's calls.** The match runs each tick and creates each object. So take `ship.update(dt)` out of your page, and move
  `new Ship()` into simulated code: `@on(Events.Started) static open() { new Ship(); }` ([Spawning](spawning.md)).
- **Keys.** A class that listens to the keyboard becomes one that extends `Input`, and the tick takes it:
  `@simulate update(keys: Keys)` ([Input](input.md)).
- **What your page handed the tick**, like the car in `coin.update(dt, car)`. Loop over `Car.findAll()` in the tick instead.
- **A method your page calls less often**, like `setInterval(() => snake.tick(), 150)`. The match calls it every tick, so count
  the time in it: `this.waited += Match.deltaTime; if (this.waited < 0.15) return; this.waited -= 0.15;`.
- **A class that stays whole**, like one that extends a Three.js object. Put its game part in a class that extends `Simulated`,
  and give that class a model with `sim.models`.
- **Lines with no certain fix**, in the build's own words.

It also lists lines that count frames, like `this.x += 2` with no `dt`. They run once a tick now, so check how fast they go.

## What each thing becomes

| In your page | In the match |
|---|---|
| `update(dt)` of a player or an enemy | `@simulate update()`, with `Match.deltaTime` ([Every tick](scripts.md#every-tick)) |
| The `requestAnimationFrame` loop | Stays, and only draws. It reads the match and changes nothing in it |
| `new Enemy()` | The same in simulated code, or `Enemy.spawn({ position })` ([Spawning](spawning.md)) |
| `class Enemy extends Phaser.GameObjects.Sprite` | `class Enemy extends Simulated`, and `sim.models(Enemy, ...)` creates its sprite |
| `this.setVelocity(120, 0)`, with an Arcade body | `body.velocity = new Vec2(120, 0)`, with a `Physics2D.Body` ([2D physics](physics2d.md)) |
| `this.physics.add.overlap(player, coins, ...)` | `@on(Physics2D.Touched)` in the coin's class ([Touches](physics2d.md#touches)) |
| `addEventListener("keydown", ...)` that controls a player | A class that extends `Input` ([Input](input.md)) |
| Places and speeds in pixels, y down | The same, with `purr({ pixels: true })` ([Count in pixels](physics2d.md#count-in-pixels)) |
| `setTimeout(..., 500)` | `await Match.wait(0.5)` in an `async` method ([Waiting](coroutines.md)) |
| `performance.now()`, `Date.now()` | `Match.time`, in seconds |
| `Math.random()` | The same. Every machine gets the same numbers ([Random](random.md)) |
| A button that changes the match | A [command](commands.md) |
| A sound, a particle, a line in the HUD | In a `View(() => ...)` ([Views](views.md)) |
