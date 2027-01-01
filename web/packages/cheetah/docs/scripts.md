<!-- Written by the framework's docs tool from its shared page scripts.md: edit that page and write it again, not this file. -->

# Simulated scripts

A script is part of the match when it is a class that extends `Simulated`. Every machine runs the match's code the same way, on
the same ticks, with the same values: it is predicted, rolled back and checked every tick. Every other script (a HUD,
a camera, a sound) stays a plain script and runs on this machine alone.

```ts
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

## Which class to extend

Extend `Simulated`. Each class is an entity of the match, and the match's code makes one: `new Enemy(3)`, or
`Enemy.spawn({ ... })`, which says where it is too (see [Spawning](spawning.md)). The page can't make one. To give it a body
or a collider, name the class in a `defineEntity`, and both make it with them
([A class with a body](spawning.md#a-class-with-a-body)).

### Constructors

A class can have a constructor, and a field can start at what you work out. The match runs them as JavaScript does: the
class above first, then the fields in the order you wrote them, then the constructor's own lines.

```ts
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

```ts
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

## The match's and this machine's

- **The match's fields** are sent, rolled back and checked every tick, and are the same on every machine. Only the
  match's code changes them.
- **Statics** of a class that extends `Simulated` are the match's too: one value for the whole match, which starts again at its
  first value when a match starts.
- **A `@local` field** is this machine's: never sent, rolled back or checked. This machine's code reads and writes it.
- **This machine's code reads the match.** A plain script, the page or a `@view` method reads a simulated object's
  fields as this frame shows them, and changes nothing of the match: to change it, send a [command](commands.md). A
  floating-point field is read blended between the last tick and this one, as a moving object is shown gliding, so a
  timer going from 0.1 back to 60 reads the values between for a frame. What must show exactly goes in an integer
  field (whole seconds left), which isn't blended.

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

```ts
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

```ts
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

## Every tick

A `@simulate` method runs every tick, on every machine, for every object of its class. Name it as you like. Within a
class, methods run in the order they're written; say otherwise where it matters:

```ts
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

A tick that changes a body or queries physics runs before the physics step. A tick that sets its animator runs
before the animator step. One that only reads its animator, or [where a bone is](animator.md#where-a-bone-is), runs after
it. One that [moves a bone](animator.md#move-a-bone) runs after it too, and before the physics step.
Ordering ticks against each other
keeps those defaults unless the order puts a tick on the other side of a step. One set to
run after every other tick runs after those that follow the physics step too. If it changes a body, it still
runs before that step, and skips the ticks after it.

`@after(Stages.Animation)` is after the animator step, in a game that has a `PurrAnimator`.

### Once per tick for the whole match

A parameterless `@simulate static` method runs once per tick even if you never spawn its class.
Give it component parameters to run once for each entity with those components. A static field
can hold simulated values such as a `Vec3`, a player ID, a counter or a list.

```ts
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

```ts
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

The match's clock (its tick, the tick's length, pausing) is on `Match`: see
[The match clock, pausing and slow motion](time-scale.md).

## When it is made, and destroyed

Two events start an object. The first comes as it is made; the second once everything made with it (the scene's
objects, a prefab's parts) has had its first, so another object it names is ready. Then the object ticks until it is
destroyed.

| Moment | Mark |
|---|---|
| As it is made | `@on(Events.EarlySpawned)` |
| Everything made with it is ready | `@on(Events.Spawned)` |
| Destroyed | `@on(Events.Destroyed)` |

The match itself starting, before any player joins, is `@on(Events.Started)` on a static method:
`@on(Events.Started) static start() { ... }`.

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

```ts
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

To change the match from this machine's code, send a [command](commands.md). What an object
does as it goes belongs in the method that hears it destroyed ([When it is made, and destroyed](#when-it-is-made-and-destroyed)).

A helper can sit inside the method that uses it, and reads that method's variables:

```ts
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

## The types a field may have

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

Math is the match's own, bit for bit the same on every machine. Random numbers are the match's too: see
[Random numbers](random.md).

A simulated class can extend another (see [Inheritance](inheritance.md)), and the match's code can wait, in the
match's time, which stops while the match is paused (see [Coroutines](coroutines.md)).

## Code over many objects

A static `@simulate` method that takes several simulated classes runs once for each object that has them all. Use it in
place of looking up another script of the same object.

```ts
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

`defineEntity` makes an entity of several classes: `StunnedGuard.spawn()` makes one with a `Guard` and a `Stunnable`.

## Data with no object

### Reading a batch in a view

One view can draw every bullet. Ask for the component each frame to get the same blended values a view would
see. Copy a field into your own buffer for an instanced mesh, or read the batch once to build your own instance
data. Rows can move when entities spawn or disappear. Use the returned count for this frame.

Use the component exported by your game. A three-component position needs three consecutive numbers per bullet.
`copyTo` returns the number of bullets. For custom packing, resolve fields once inside `read` and use them before
the callback returns. No model or JavaScript object is created for each bullet.

```ts
import type { Component, Simulation, Vector3 } from "@purrnet/cheetah";

let positions = new Float32Array(0);
export function update(sim: Simulation, Bullet: Component<{ position: Vector3 }>) {
    const bullets = sim.findAll(Bullet);
    if (positions.length < bullets.count * 3) positions = new Float32Array(bullets.count * 6);
    return bullets.copyTo(positions, "position");
}
```

For example, the second axis of each position gives you the heights.

```ts
bullets.read(rows => {
    const position = rows.field("position");
    for (let i = 0; i < rows.count; i++) heights[i] = position(i, 1);
});
```

A line the match can't run is refused before Play, at its line, with what to write instead.
