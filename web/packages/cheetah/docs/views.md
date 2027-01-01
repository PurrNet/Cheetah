<!-- Written by the framework's docs tool from its shared page views.md: edit that page and write it again, not this file. -->

# What only this machine shows

Your simulated code is the match: it runs the same on every machine, rolled back and checked. What a machine shows
(an animation, a sound, a UI panel, particles) is that machine's, and you write it apart from the match. A
class that extends `Simulated` holds both: the match's fields and code, and beside them what this machine shows of it.

```ts
import { local, MatchEvent, on, Simulated, verified, view, View, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { deathScreen, gameOverPanel, hitSound, playHit } from "./ui.js";

export class Damage extends MatchEvent {
    amount: i32 = 1;
}

export class Knight extends Simulated {
    hp: i32 = 10;

    @on(Damage) hurt(d: Damage) {                              // the match
        this.hp -= d.amount;
        View(() => playHit(this));                             // this machine, once the tick has run there
        if (this.hp <= 0) View({ verified: true }, () => deathScreen.open());  // ...once the server confirmed the tick
    }

    @on(Damage) @local showHurt(d: Damage) {                   // this machine, when it hears the event
        hitSound.play();
    }

    @view show(model: Object3D) {                              // this machine, every frame
        gameOverPanel.hidden = this.hp > 0;
    }
}
```

- **`View(() => ...)`**, where the cause is: each machine runs the lambda once, after the tick has run there, as it
  predicts it; with `verified: true`, once the server has confirmed the tick. What the lambda reads of the match is
  copied at the line it stands on, and it changes nothing of the match. It runs once, so what a machine that joins
  later must see goes in a `@view` method.

- **A method marked `@on(T) @local`** hears an event of the match on this machine, as this machine predicted the tick: a rollback
  may take it back, so let it start an effect, not count. A method marked `@on(T) @local @verified` hears it once the server confirmed
  the tick. Network rollback can't take that confirmation back. Playing a [recording](testing.md)
  can deliver the event again.
- **A `@view` method** runs on this machine every frame, reading the match's fields as this frame has them: a health
  bar, a panel shown while something is true, a model's wobble.
- **A `@local` field** is this machine's: never sent, rolled back or checked. Only this machine's code reads and
  writes it.

## Show or hide an object

Keep a field of the match that says which object is seen, and set both from it in a `@view` method:

```ts
import { command, Simulated, view, withOwnership } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Racket extends Simulated {
    raised = false;                      // the match's

    @command @withOwnership lift(up: boolean) {
        this.raised = up;
    }

    @view show(model: Object3D) {        // this machine, every frame
        model.getObjectByName("RacketUp")!.visible = this.raised;
        model.getObjectByName("RacketDown")!.visible = !this.raised;
    }
}
```

Every frame shows the field as it is now: from this machine's first frame, for a player who joins later, and after a
prediction the server didn't agree with. Code that runs once, when the field changes, misses all three. Keep that for what
plays once, such as a sound.

This only shows and hides. When another object has to feel it (a collider that should stop touching, simulated code that
should stop), it's the match's to change, in your simulated code.

## Motion between ticks is drawn for you

The match runs a fixed number of ticks a second, and the screen draws more frames than that. Each frame, what you read of
the match is already blended between its last two ticks, so you never write that smoothing yourself:

| Where the value is | What a frame sees |
|---|---|
| A simulated object's position, rotation and scale | Blended. After a wrong prediction, position and rotation also ease to the right place |
| A field with a decimal number, a vector of them, a rotation or a color | Blended |
| Such a field inside a struct that is itself a field | Blended |
| A whole number or a vector of them, a bool, an enum or text | The latest tick's value |
| **Anything in a list, an array, a map or a set**, decimal numbers and vectors too | The latest tick's value |

**So a whole number or a bool changes before the object gets there.** On the frame where `grounded` turns true, the character
is still drawn a little above the floor, up to a tick behind. A landing effect placed at the object's position, or a test that
reads both, sees them disagree. Compare the two in simulated code, where they are of the same tick, and keep the answer
in a field.

**What another player spawns is drawn from where it began.** Their input reaches your machine a moment late, so a ball they
kicked has already flown some way when you first hear of it. It still appears where they kicked it, then catches up with
where the match has it, 180 ms at most. It takes the straight way there, so a ball that bounced meanwhile cuts that corner.
To show one where it already is instead, [snap it](spawning.md#teleporting) as it spawns, in the match's early spawned event.

A collection isn't blended because its items come and go: item 3 may be another thing than item 3 of the tick before.
Something that moves and is kept in one is therefore drawn in steps, 30 times a second at 30 ticks.

A [state that is a class](state-machines.md) is blended while it's of the same class. When it changes to another, a frame
sees the new state's own values at once.

**Make each thing that moves a simulated object of its own.** Thrown crates are the usual case. Instead of one list with
every crate's position, spawn a crate for each:

```ts
import { Match, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class ThrownCrate extends Simulated {
    velocity = Vec3.zero;

    @simulate fly() {
        this.velocity = this.velocity.add(new Vec3(0, -9.81 * Match.deltaTime, 0));
        this.position = this.position.add(this.velocity.scale(Match.deltaTime));   // every frame draws it between two ticks
    }
}
```

[Spawn](spawning.md) one when it's thrown, and visit them all with `T.findAll()`. A crate that lies still costs little to
keep. A body of the match's [physics](physics.md) is blended the same way.

- **Keep a position in decimal numbers.** One kept as whole millimeters or whole degrees is shown in steps. The match
  gives every machine the same decimal results, so there's no need to round for that.
- **Keep an angle as a rotation**, or [mark the field](#smooth-corrections-on-a-model-you-place-yourself). A plain number
  going from 359 to 1 is blended through 180.
- **A jump on purpose**, like a teleport or a round starting over, is blended too. `this.snap()` shows the new place at once.
- **Collections stay right for what doesn't move**: scores, an inventory, which walls are broken.

## Smooth corrections on a model you place yourself

The simulation already smooths prediction errors on the position and rotation of simulated transforms and physics
bodies. If the engine places the model for you, there's nothing to add. Scale gets ordinary interpolation between ticks.

For a model you place yourself, mark the **match fields** that hold its position and rotation. Suppose your
simulation tracks the tip of a crane. Here's how to place a visual child called Hook at that tip every frame.

```ts
import { position, Quat, rotation, Simulated, Vec3, view } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Crane extends Simulated {
    @position tip = Vec3.zero;
    @rotation turn = Quat.identity;

    @view show(model: Object3D) {
        const hook = model.getObjectByName("Hook")!;
        const p = this.tip, q = this.turn;
        hook.position.set(p.x, p.y, p.z);
        hook.quaternion.set(q.x, q.y, q.z, q.w);
    }
}
```

Use a floating-point number or vector for position, and a quaternion or an angle in radians for rotation.
Rotations take the shorter arc. A field's name alone has no effect.

When a prediction is wrong, the match corrects immediately. The next frame keeps the hook where you saw it
and eases out the difference. How long that takes follows the connection: half the error is gone in about 0.7 of the time
your machine runs ahead of the server, so some 25 ms at a ping of 10, and never more than 75 ms. The rest goes at a steady speed, so the hook is where the match has
it after about 2.4 times that, 180 ms at most, unless another one adds to it. New motion still shows up as usual.
Read the marked fields directly each frame. Adding another smoothing step would make the hook lag.
Unmarked floating-point fields still blend between ticks but can jump on a correction.

An object that another player's late input spawned eases the same way, from the values the marked fields had in the tick
that made it.

If you use sharding or a prediction range, a marked 2D or 3D position can also determine where the entity is.
The first eligible position takes priority over the transform. Mark the entity's world position first if you
also track a local offset like the crane tip.

For a teleport, call `this.snap()` (or `entity.snap()`) in the match to clear the error and show the new pose immediately.

## Make corrections softer or sharper

The **correction smoothing** says how softly an object moves to its right place after a wrong prediction: `1`, the default,
adapts to the player's ping, `2` takes twice as long and `0` jumps at once. It covers everything the simulation smooths and
changes only what this machine shows, so each player can have their own.

```ts
sim.correctionSmoothing = 0.5; // or as the page loads it: Simulation.load(game, { correctionSmoothing: 0.5 })
```

## Reacting when a field changes

To run code when a simulated field changes, bind a field-change handler instead of polling the previous value. It runs in the match, or on this machine when it hears the change.

```ts
import { local, onChanged, Simulated, verified, type f32, type i32 } from "@purrnet/cheetah";
import { hitSound } from "./ui.js";

export class Forge extends Simulated {
    heat: f32 = 0;
    transitions: i32 = 0;

    @onChanged("heat")
    onHeatChanged(oldHeat: f32, newHeat: f32) {
        if (newHeat > oldHeat) this.transitions += 1;
    }

    @onChanged("heat") @local @verified
    onHeatVerified(oldHeat: f32, newHeat: f32) {
        if (newHeat >= 100 && oldHeat < 100) hitSound.play();
    }
}
```

A field-change handler accepts `()`, `(newValue)`, or `(oldValue, newValue)` matching the watched field's type (numbers, booleans, enums, vectors, rotations, colors, entities, or plain structs).

## A line left in the match

In the match's code, a line that reaches the page's objects (a Three.js model, a sound, the DOM) is refused at its line.

```ts
@on(Damage) hurt(d: Damage) {
    this.hp -= d.amount;
    hitSound.play();   // refused (PTS0003): write it in View(() => hitSound.play()),
}                      // an @on(Damage) @local method or a @view
```

## A View with a name

A method marked `@viewCall` is a View you call: where the match's code calls it, the call is a `View(() => ...)` around that
call. Write it for an effect several places start, or one with more than a line to it.

- Its body is this machine's, as a View's lambda is: it reaches the page's objects (a Three.js model, a sound, the DOM) and changes nothing of the match.
- Its arguments are worked out in the match, at the call, and handed to it: numbers, bools, text, enums and vectors.
  A parameter's default is sent where the call leaves it out.
- Called on another class that extends `Simulated`'s object, it runs on that object, on each machine that shows it.
- A static one needs no object: call it from any of the match's code.
- `@viewCall({ verified: true })` waits until the server has confirmed the tick, at every call.
- Called from this machine's own code (a `@view` method, a method marked `@on(T) @local`, a View's lambda), it is a plain call.
- It returns nothing.

Another class that extends `Simulated`'s object is an argument it takes, too.

A parameter's default is a literal (`1`, `0.5`, `true`, `"hit"`).

```ts
import { MatchEvent, on, Simulated, viewCall, type f32, type i32 } from "@purrnet/cheetah";

export class Damage extends MatchEvent {
    amount: i32 = 1;
}

export class Knight extends Simulated {
    hp: i32 = 10;
    title: string = "Knight";
    rival: Knight | null = null;

    @viewCall playHit(amount: i32) {                           // plain TypeScript: the page's own
        console.log(amount > 3 ? "stagger" : "hit");
    }

    @viewCall cheer(loud: f32) {
        console.log("cheer", loud);
    }

    @viewCall({ verified: true }) playDeath() {                // once the server confirmed the tick
        console.log(this.title, "fell");
    }

    @viewCall static flash(who: string, hp: i32) {
        document.title = `${who} at ${hp}`;
    }

    @on(Damage) hurt(d: Damage) {                              // the match
        this.hp -= d.amount;
        this.playHit(d.amount);                                // a View: this knight's object, on each machine
        if (this.rival !== null) this.rival.cheer(0.5);        // ...the other knight's object
        Knight.flash(this.title, this.hp);                     // ...no object
        if (this.hp <= 0) this.playDeath();
    }
}
```

## Static views

A static view runs once per matching entity each frame. All its component parameters come from the same
entity. If one is missing, the view skips that entity. The class containing the method adds no filter.
Keep simulation changes in ticks, commands or simulated events.

`@view static show(knight: Knight, body: Physics3D.Body)` reads every matching entity, even without
a model. Use an instance `@view` to receive the Three.js model.

## Thousands that look the same

`sim.models` makes a model of its own for each entity, and Three.js or Babylon.js draws each with a call of its own. For
hundreds or thousands of one look (crates, bullets, grass that burns), draw them all in one call:

```ts
import { Simulated } from "@purrnet/cheetah";

export class Crate extends Simulated {
    open = false;
}
```

The page gives them one geometry and one material:

```ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { Crate } from "./crate.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(60, canvas.clientWidth / canvas.clientHeight, 0.1, 500);
const sim = await Simulation.load(game, { scene, canvas, start: true });

const crates = sim.instances(Crate, new THREE.BoxGeometry(), new THREE.MeshStandardMaterial());
const wood = new THREE.Color("#b5895a"), empty = new THREE.Color("#5a4630");

renderer.setAnimationLoop(() => {
    sim.frame();
    sim.entities(Crate).forEach((crate, i) => crates.setColorAt(i, crate.open ? empty : wood));
    if (crates.instanceColor) crates.instanceColor.needsUpdate = true;
    renderer.render(scene, camera);
});
```

- The match places each one, as it places a model. A crowd that stands still costs next to nothing.
- `crates` is Three.js's own `InstancedMesh`. Its instance `i` is `sim.entities(Crate)[i]`, so a ray's
  `hit.instanceId` says which entity it hit. The numbers shift when an entity goes: color by the list each frame, as here,
  or each time it changed.
- They share one geometry and one material (or an array of materials, for the geometry's groups). There is no model of
  each, so a `@view` that takes the model is refused, and so are an animator and a wheel's `mesh`: show those with
  `sim.models`.
- If an entity matches two calls of `sim.instances` or `sim.models`, the first one shows it. Name the special class first.

With Babylon.js, pass one mesh, which has its geometry and material:

```ts
import { MeshBuilder, type Scene } from "@babylonjs/core";
import type { Simulation } from "@purrnet/babylon";
import { Crate } from "./crate.js";

export function showCrates(sim: Simulation, scene: Scene): void {
    const crates = sim.instances(Crate, MeshBuilder.CreateBox("crate", {}, scene));
    crates.thinInstanceRegisterAttribute("color", 4);

    scene.onBeforeRenderObservable.add(() => {
        sim.entities(Crate).forEach((crate, i) =>
            crates.thinInstanceSetAttributeAt("color", i, crate.open ? [0.4, 0.3, 0.2, 1] : [0.7, 0.5, 0.4, 1], false));
        crates.thinInstanceBufferUpdated("color");
    });
    scene.onPointerPick = (_, pick) => {
        if (pick.pickedMesh === crates) console.log(sim.entities(Crate)[pick.thinInstanceIndex]);
    };
}
```

- `crates` is the mesh you passed, drawn once for every crate by Babylon.js's thin instances. The match places it and
  disposes it when it closes. Its material stays.
- Pass a mesh with no position, rotation or scale of its own, and no other meshes in it. The error for one that has them
  says how to make it one.

To read one number of thousands of entities, take it by name: `sim.get(entity, Crate, "open")` reads that field alone,
where `sim.get(entity, Crate)` makes an object of all of them.

## What a View is handed

What the lambda reads of the match is handed to it: numbers, bools, enums, vectors, rotations and colors, and an
entity. A line inside the lambda that changes the match is an error; one that calls the match's code says to work its
value out on the line before.

## What a view doesn't do

A view shows; it doesn't move, switch off or make what the match holds.

This machine's code that moves a simulated object, turns one off or makes one is an error: move or turn a child that
only shows (a model with nothing simulated on it), or do it in the match's code.
