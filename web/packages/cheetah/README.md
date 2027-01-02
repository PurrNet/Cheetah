# `@purrnet/cheetah`

Deterministic, server-authoritative, predicted, and rolled-back multiplayer simulation for web games, written in TypeScript and compiled to WebAssembly by `@purrnet/vite`.

Draws nothing by itself. Pair with [`@purrnet/three`](https://www.npmjs.com/package/@purrnet/three) to render with Three.js, [`@purrnet/r3f`](https://www.npmjs.com/package/@purrnet/r3f) with React Three Fiber, [`@purrnet/babylon`](https://www.npmjs.com/package/@purrnet/babylon) with Babylon.js, [`@purrnet/pixi3d`](https://www.npmjs.com/package/@purrnet/pixi3d) with PixiJS 3D, [`@purrnet/pixi`](https://www.npmjs.com/package/@purrnet/pixi) with PixiJS or [`@purrnet/phaser`](https://www.npmjs.com/package/@purrnet/phaser) with Phaser, or drive `Simulation` directly from your own renderer.

More pages, in `docs/`: [Testing a game](https://purrnet.github.io/Cheetah/testing.html?engine=web) (headless checks, two machines), [What only this machine shows](https://purrnet.github.io/Cheetah/views.html?engine=web), [Who may join a match](https://purrnet.github.io/Cheetah/who-joins.html?engine=web), [The match clock, pausing and slow motion](https://purrnet.github.io/Cheetah/time-scale.html?engine=web), [Finishing a match and its result](https://purrnet.github.io/Cheetah/match-result.html?engine=web), [Sharing simulation libraries](https://purrnet.github.io/Cheetah/shared-libraries.html?engine=web), [Trying simulation edits together](https://purrnet.github.io/Cheetah/shared-play.html?engine=web), [Playing together with Consensus](https://purrnet.github.io/Cheetah/consensus.html?engine=web). The build's options are in [`@purrnet/vite`](https://www.npmjs.com/package/@purrnet/vite).

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The current setup steps, as commands and file edits, are at `https://purrnet.dev/api/mcp?engine=three-js`.
Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Mental model: simulation vs. view

Simulated code runs identically on every machine and inside rollback. Visuals, audio, Three.js objects, and DOM live outside the match:

- **Simulated state**: fields on a class extending `Simulated` (`f32` / `number`, `i32`, `bool`, `string`, `Vec2`, `Vec3`, `Quat`, `PlayerID`, entity refs, arrays, `Map`, `Set`, structs) and `static` fields on it.
- **Structs**: a type of fields, `type Cell = { x: i32; y: i32 }`, is a struct of the game's wherever simulated code names it. Simulated code makes one with every field (`{ x: 1, y: 2 }`) and copies one with `{ ...cell }`; the page reads and passes plain objects.
- **Simulated methods**: `@simulate` (runs every tick), `@on(Event)` (runs when an event is sent), `@command` (sent from the page or UI; add `@withOwnership` so only the owner can invoke it, and `@secret` so no other player gets what it was called with).
- **What a player's machine predicts**: `@shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; }` says whether that player's machine predicts the object, in place of the `prediction` and `predictionRange` settings. It only reads the match and `PlayerCamera.of(player)`, may call `console.log`, and code can call it as any other method.
- **Input**: a class extending `Input`. Its `sample(devices)` is simulated code too: it runs in the match's WebAssembly on the player's own machine, once a tick, and reads only `devices`, the camera the page draws with among them ([Aiming with the pointer](#aiming-with-the-pointer)). It can't read the page's own variables (a slider); send such a value with a `@command` instead.
- **Motion between ticks is drawn for you**: each frame, an entity's `position` and `rotation`, and its `f32`, `Vec2`, `Vec3` and `Quat` fields, are already blended between the last two ticks. Don't write an interpolation of your own. `i32` fields and **anything inside a list, `Map` or `Set`** (a `Vec3[]` too) are the latest tick's, so a position kept there moves in steps: make each thing that moves (a thrown crate, a car, a bullet) a `Simulated` class and `spawn` it. See `docs/views.md`.
- **View / local-only code** (never simulated, runs in the browser):
  - `@local` fields: per-machine state (animation timers, flash counters).
  - `@view` methods: run once per rendered frame on the entity's Three.js model.
  - `@viewCall` methods: your own method (a sound, an effect) that simulated code calls, `this.playHit(3)`; the call is sent with the tick and every machine runs the method once (`@viewCall({ verified: true })` waits for the server). On another object, `rival.cheer(1)`, or `static`.
  - `View(() => { ... })`: inline one-shot visual/audio effect inside a simulated method; outer simulated values read inside are copied automatically when the tick runs (pass `View({ verified: true }, () => { ... })` to fire only after server confirmation).
  - `@on(Event) @local` (and `@verified`): reacts to match events on this machine only.
  - `@worker static async name(...): Promise<T>`: long work (a terrain's heights, a path) off the page's thread. Written as simulated code that reaches only its parameters; started by calling it and awaited from a `@view async` method or any page code (`const heights = await Terrain.buildHeights(this.seed, 32);`). A `@view async` method isn't called again for its object until it is done. Simulated code can't start one (`PTS0014`).
  - `@worker({ priority: "background" })` is the priority of every call of that worker (`"normal"`, `"urgent"` or `"background"`). `Workers.start(Terrain.buildHeights, { priority: "urgent" }, seed, 32)` starts one call with its own priority and returns a `WorkerTask`: `await task` like a promise, `task.setPriority("urgent")` while it waits for a thread, and `task.cancel()` to stop it. What awaits a cancelled task never goes on, and a `@view async` that awaits it is called again.

What decides the game belongs in the simulation, even when only one player sees it change: a door, a switch, a puzzle's progress, a board. State kept on the page is this machine's alone, so the other players never see it, a rollback doesn't undo it, and a player who joins late doesn't have it ([Puzzle state](#puzzle-state-belongs-in-the-simulation)).

## Quick example

```ts
import {
  Events, Input, Match, MatchEvent, Simulated, Vec2, Vec3, View, noPlayer,
  local, on, simulate, view, type Devices, type PlayerID, type i32,
} from "@purrnet/cheetah";
import type { Object3D } from "three";

export class Controls extends Input {
  move = Vec2.zero;
  run = false;
  fire = false;

  sample(devices: Devices): void {
    const k = devices.keyboard;
    this.move = new Vec2(
      (k.d.pressed || k.rightArrow.pressed ? 1 : 0) - (k.a.pressed || k.leftArrow.pressed ? 1 : 0),
      (k.w.pressed || k.upArrow.pressed ? 1 : 0) - (k.s.pressed || k.downArrow.pressed ? 1 : 0),
    );
    this.run = k.leftShift.pressed;
    this.fire = k.space.down || devices.mouse.left.down;
  }
}

export class Hit extends MatchEvent {
  attacker: PlayerID = noPlayer;
  at = Vec3.zero;
}

export class Coin extends Simulated {
  // The match started, before anyone joined: build the world here
  @on(Events.Started) static start() {
    for (let i: i32 = 0; i < 8; i++) Coin.spawn({ position: new Vec3(i * 2 - 7, 0.5, 4) });
  }
}

export class Player extends Simulated {
  hp: i32 = 3;
  score: i32 = 0;
  @local flash = 0;

  @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
    for (const theirs of Player.findAll()) {
      if (theirs.owner === e.player) return;   // they came back, and still have it
    }
    Player.spawn({ position: new Vec3(0, 1, 0), owner: e.player });
  }

  @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
    for (const p of Player.findAll()) {
      if (p.owner === e.player) p.destroy();
    }
  }

  @simulate step(controls: Controls) {
    const dir = new Vec3(controls.move.x, 0, -controls.move.y);
    const speed = controls.run ? 10 : 6;
    if (dir.lengthSq() > 0) {
      this.position = this.position.add(dir.normalized().scale(speed * Match.deltaTime));
    }
    for (const coin of Coin.findAll()) {
      if (coin.position.distance(this.position) < 1) {
        this.score += 1;
        coin.destroy();
      }
    }
  }

  @on(Hit) onHit(e: Hit) {
    this.hp -= 1;
    const hitAt = e.at;
    View(() => { this.flash = 1; /* spawn particle burst at hitAt */ });
  }

  @view animate(model: Object3D) {
    this.flash = Math.max(0, this.flash - 0.05);
    model.scale.setScalar(1 + this.flash * 0.2);
  }
}
```

## Parenting and local coordinates

```ts
// In simulated code, attach an existing rider at a seat offset.
rider.setParent(rig, false);
rider.localPosition = new Vec3(0, 1, 0);
rider.localRotation = Quat.identity;

// Spawn directly under the rig, or detach while keeping the world pose.
const lamp = Lamp.spawn({ parent: rig, localPosition: Vec3.up });
if (passenger.parent === rig) passenger.setParent(null);
```

`setParent(rig)` keeps the world pose. Pass `false` to keep the local pose, including local
coordinates you write in the same tick. The link changes at tick end, so `parent` still
reads the previous link until then. A root has `parent === null`.

Both simulated classes and `defineEntity` bundles accept a parent at spawn. With a parent,
use `localPosition`, `localRotation` and `localScale` for offsets, or `position` and `rotation`
for a world pose. Choose one space per spawn. A parent alone puts the child at its origin.
Physics bodies and character controllers own their poses and cannot participate in parenting.

On the page, read the live handle's `parent`, local fields, and world `position` and `rotation`.
Three.js attaches the model under its parent's model or a group and returns it to the scene
when detached. Send a command to change the hierarchy from the page.

## Events: `entity.send` vs. `Match.send`, and when handlers run

- `target.send(Hit, { attacker, at })` reaches the **instance** `@on(Hit)` methods on the target's components. With `defineEntity({ pilot: Pilot, vault: Vault })`, both components can listen with `@on(Hit) @local`. Add `@verified` to wait for server confirmation.
- `Match.send(RoundOver, { winner })`: match-wide event heard by **static** `@on(RoundOver)` methods.
- **Handlers run at the end of the tick**, after every `@simulate` method, in the order the events were sent. Each handler sees what the handlers before it changed, so two hits in one tick land one after the other: `this.hp -= 1` twice, and a check `if (this.hp === 0)` in the handler is true for exactly one of them. Sending an event never gives the sender an answer in the same method: a value you need right away, work it out in a local (`const left = target.hp - 1;`) and use that.

## Puzzle state belongs in the simulation

Plates a player stands on and the door they open are the match's: written in simulated code, every machine agrees on them, a rollback puts them back and a late joiner sees the door open. The page only shows them.

```ts
import { Events, Simulated, Vec3, after, on, simulate, view } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { Player } from "./player.js";

export class Plate extends Simulated {
  pressed = false;

  @on(Events.Started) static build() {
    Plate.spawn({ position: new Vec3(-3, 0, 0) });
    Plate.spawn({ position: new Vec3(3, 0, 0) });
    Door.spawn({ position: new Vec3(0, 1, -6) });
  }

  @simulate weigh() {
    let held = false;
    for (const player of Player.findAll()) {
      if (player.position.distance(this.position) < 1) held = true;
    }
    this.pressed = held;
  }
}

export class Door extends Simulated {
  open = false;

  @simulate @after(Plate) check() {   // after every plate weighed this tick
    let all = true;
    for (const plate of Plate.findAll()) {
      if (!plate.pressed) all = false;
    }
    this.open = all;
  }

  @view show(model: Object3D) {
    model.visible = !this.open;        // the page shows what the match decided
  }
}
```

## A board without a model: a static `@view`

A board game's state is one entity with a list. It needs no Three.js model: a **static** `@view` gets every entity of its parameter's class each frame, model or not, and draws it however the page likes (DOM, a canvas, meshes it made itself).

```ts
import { Events, Simulated, on, command, view, noPlayer, type PlayerID, type Sender, type i32 } from "@purrnet/cheetah";

const discs: HTMLElement[] = [];   // the page's own cells, made by the page

export class Board extends Simulated {
  cells: i32[] = [];
  turn: i32 = 1;
  moves: i32 = 0;
  revision: i32 = 0;
  static red: PlayerID = noPlayer;
  static blue: PlayerID = noPlayer;

  @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
    if (Board.red === e.player || Board.blue === e.player) return;   // they came back to their side
    if (Board.red === noPlayer) Board.red = e.player;
    else if (Board.blue === noPlayer) Board.blue = e.player;
  }

  @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
    if (Board.red === e.player) Board.red = noPlayer;
    if (Board.blue === e.player) Board.blue = noPlayer;
  }

  @on(Events.Started) static start() { Board.spawn({}); }

  @on(Events.Spawned) fill() {
    for (let i: i32 = 0; i < 42; i++) this.cells.push(0);
  }

  @command drop(column: i32, expected: i32, sender?: Sender) {
    if (expected !== this.revision || column < 0 || column >= 7) return;
    if (Board.red === noPlayer || Board.blue === noPlayer) return;
    if (this.turn === 1 && sender! !== Board.red) return;
    if (this.turn === 2 && sender! !== Board.blue) return;
    for (let row: i32 = 5; row >= 0; row--) {
      const at = row * 7 + column;
      if (this.cells[at] === 0) {
        this.cells[at] = this.turn;
        this.turn = 3 - this.turn;
        this.moves++;
        this.revision++;
        return;
      }
    }
  }

  @command reset(expected: i32, sender?: Sender) {
    if (expected !== this.revision || this.moves !== 42) return;
    if (sender! !== Board.red && sender! !== Board.blue) return;
    for (let i: i32 = 0; i < 42; i++) this.cells[i] = 0;
    this.turn = 1;
    this.moves = 0;
    this.revision++;
  }

  @view static draw(board: Board) {                  // every frame, for each Board
    for (let i = 0; i < board.cells.length && i < discs.length; i++) {
      discs[i]!.dataset.player = String(board.cells[i]);
    }
  }
}
```

Set `maxPlayers: 2` for this example. The first player takes red. The second takes blue. Play waits
for both seats, and a replacement takes the empty seat. On the page, get `const board = sim.entities(Board)[0]`.
When a player clicks, send `board.drop(column, board.revision)` using the revision they saw. The match
checks the sender and turn. If both click at once, only the player whose turn it was can move.

Either player can call `board.reset(board.revision)` when the board is full. The revision keeps
increasing across resets, so a delayed click from the previous game can't place the first disc.
See [Testing](https://purrnet.github.io/Cheetah/testing.html?engine=web) for a local relay and two browser processes.

## Input devices

`Input.sample(devices)` reads these each tick. Every button has:

| Member | Meaning |
|---|---|
| `pressed` | Held at any point since the last tick, so a tap shorter than a frame still counts |
| `down` | Went down this tick |
| `up` | Went up this tick |

- **`devices.keyboard`**: keys by their physical position (`KeyboardEvent.code`), so `w` is the key left of `e` on any layout. `a`–`z`, `digit0`–`digit9`, `space`, `enter`, `escape`, `tab`, `backspace`, `insert`, `delete`, `home`, `end`, `pageUp`, `pageDown`, `upArrow`, `downArrow`, `leftArrow`, `rightArrow`, `leftShift`, `rightShift`, `leftCtrl`, `rightCtrl`, `leftAlt`, `rightAlt`, `capsLock`, `f1`–`f12`, `minus`, `equals`, `leftBracket`, `rightBracket`, `backslash`, `semicolon`, `quote`, `comma`, `period`, `slash`, `backquote`, `numpad0`–`numpad9`, `numpadEnter`, `numpadPlus`, `numpadMinus`, `numpadMultiply`, `numpadDivide`, `numpadPeriod`. Keys typed into the page's own fields (`input`, `textarea`, `select`, anything editable) are the page's, not the game's; a page that loses focus lets every key go.
- **`devices.mouse`**: `position` (a `Vec2` in CSS pixels on the game's element, from its **bottom left**, `y` up), `delta` (pixels moved since the last tick, `y` up), `scroll` (wheel lines since the last tick, `y` positive away from the user), and the buttons `left`, `right`, `middle`, `back`, `forward`. The game's element is `LoadOptions.canvas` (`@purrnet/three` passes yours), else the whole window.
- **`devices.pointer`**: the mouse or the first finger, whichever moved last: `position` and `delta` as the mouse's, `press` (a button), `touch` (true when it's a finger).
- **`devices.gamepad`**: the first connected gamepad with the browser's standard mapping. `connected`, `leftStick` and `rightStick` (`Vec2`, each axis -1 to 1), `leftTrigger` and `rightTrigger` (0 to 1), and the buttons `buttonSouth`, `buttonEast`, `buttonWest`, `buttonNorth`, `leftShoulder`, `rightShoulder`, `leftStickButton`, `rightStickButton`, `start`, `select`, `dpad.up`, `dpad.down`, `dpad.left`, `dpad.right`.

**One player a machine.** Each machine is one player, and its devices are that player's. Local multiplayer (two players on one machine, each with their own keys or gamepad) isn't supported: there's no way to pair devices with players. Two players play from two machines (or two browsers, [Testing](https://purrnet.github.io/Cheetah/testing.html?engine=web)).

### Aiming with the pointer

`devices.camera` is the camera the page draws the game with, on the player's own machine, and `devices.screen` the
game's screen there. What `sample` asks of them is worked out on that machine each tick and sent as the player's
input, so every machine uses the same answer:

```ts
import { Input, Vec2, Vec3, type Devices } from "@purrnet/cheetah";

export class Controls extends Input {
    aim = Vec3.zero;
    lookAhead = Vec3.zero;
    across = 0;

    sample(devices: Devices) {
        const ray = devices.camera.pointerRay();   // { origin, direction }: from the camera through the pointer
        const ground = ray.pointAtHeight(0);       // the ground (y = 0) under the pointer, or null at the sky
        if (ground) this.aim = ground;
        const middle = new Vec2(devices.screen.width / 2, devices.screen.height / 2);
        this.lookAhead = devices.camera.screenToWorld(middle, 10);   // 10 ahead of the camera, at the screen's middle
        this.across = devices.mouse.position.x / devices.screen.width;
    }
}
```

A twin-stick shooter turns toward the ground under its player's pointer with nothing else: `@simulate aimAt(controls:
Controls)` reads `controls.aim`, and on every machine it's that player's.

| Member | Meaning |
|---|---|
| `camera.pointerRay()` | The ray from the camera through `devices.pointer` (the mouse, or the finger on a touchscreen): `origin` on the camera's near plane, `direction` a unit vector |
| `ray.pointAtHeight(y)` | Where the ray meets the level plane at height `y`, or `null` where it never does: it points away from the plane (a pointer at the sky), runs level with it, or no camera is known yet. Check it (`if (p)`, `p !== null`) or give a fallback (`?? Vec3.zero`); using it unchecked is refused (PTS0002), with the check written out |
| `camera.screenToWorld(point, depth)` | The place at `point` (pixels from the bottom left, as `mouse.position`) `depth` along the camera's view from the camera |
| `camera.position`, `camera.quaternion`, `camera.fov`, `.aspect`, `.near`, `.far` | The camera itself, by Three.js's names and meanings (it looks down its own -z), as this frame's input carries it (`PlayerCamera`): a tenth of a millimetre and 1/16777216 of a turn |
| `camera.getWorldDirection()` | The way it looks, a unit vector (its -z in the world), as Three.js's `getWorldDirection` gives it, with no target |
| `screen.width`, `screen.height` | The game's element (`LoadOptions.canvas`) in pixels, or the window's |

- **Which camera**: with `@purrnet/three`, the one the scene was last drawn with (`renderer.render(scene, camera)`),
  so a camera that follows the player is asked where it is. A page that draws the game itself names its camera, as it
  loads or at any time after (again to switch cameras); a camera named so is asked instead of the one drawn, with
  `@purrnet/three` too:

  ```ts
  const sim = await Simulation.load(game, { canvas: renderer.domElement, camera, start: true });
  sim.camera(closeUp);   // from the next frame on
  ```

  It's a Three.js camera, or anything with Three.js's `matrixWorld` and `projectionMatrixInverse`, read each frame as
  it was last drawn. Pass the canvas you draw on as `LoadOptions.canvas`, so the pointer and the screen are measured on
  what the camera shows. Until a camera is known the answers are zero (`pointAtHeight` gives `null`). A page that has
  named none two seconds in is told so in the console, whether or not its input reads `devices.camera`.
- **Keep what it means, not the pixels**: another player's screen is another size. Keep a place in the world, a ray
  or a fraction of the screen (`across` above); a pixel place read in `sample` is fine for working those out.
- **What is sent**: the camera itself, in every input, whatever `sample` reads. `PlayerCamera.of(player)` has it in
  simulated code, and a replay shows the match through that player's eyes with it. The pointer and the screen are the
  player's own machine's: of those, only what `sample` keeps in the input's fields is sent.

## Multiplayer sessions

By default, `Simulation.load` starts a match on this page alone. An invite URL such as `?join=K7QF2M` already joins that room during load. Skip the manual join for an invite. For a page that decides when to join, use a separate parameter such as `?room=K7QF2M` and call `Session.join` yourself. `Session` (from `@purrnet/cheetah`) opens it to others or joins another:

```ts
import { Session } from "@purrnet/cheetah";

const opened = await Session.open();          // host: done once others can join
menu.say(opened.ok ? opened.room : opened.message);

const joined = await Session.join(roomCode);  // join the host's room, like "K7QF2M"
if (!joined.ok) menu.say(joined.message);     // why it failed, in words to show

Session.leave();                              // leave the current match
Session.onDisconnected(({ reason, message }) => {
    menu.say(message || (reason === "server-left" ? "The host left." : "Disconnected: " + reason));
});
```

| Member | What it does |
|---|---|
| `open()` | Lets others join this machine's match. The code appears in `Session.room` and `sim.status.room`. Await it to know how it went. `open({ code: "FRXDAY" })` asks for a code of your own: 6 letters and digits, without I, O, 0 and 1 |
| `join(code)` | Joins a match by its host's code (letters and digits; a dedicated server's is `server/match`). Await it to know how it went |
| `leave()` | Leaves the current match |
| `start()` | Starts a new match on this machine (after leaving one) |
| `close()` | Stops new players from joining; current players stay |
| `end()` | Ends this machine's match for everyone |
| `kick(player, message?)`, `kickAll(message?)`, `ban(player, message?)`, `unban(player)` | On the machine that runs the match |
| `room` | The code others join with, or `""` |
| `region` | Where the match's Consensus room is, like `"france"`, or `""` |
| `players` | The players in the match, this machine's too |
| `onConnected(listener)` | Calls `listener()` once this machine is in a match, one of its own too. `players` has everyone by then |
| `onPlayerJoined(listener)`, `onPlayerLeft(listener)` | Calls `listener(player)` when another player joins or leaves |
| `onRoomChanged(listener)` | Calls `listener(room)` when the code comes, and with `""` once nobody can join |
| `onHostChanged(listener)` | Calls `listener(here)` when the host left and another player's machine runs the match: `true` if it's this one |
| `onDisconnected(listener)` | Calls `listener({ reason, message })` when this machine leaves, is removed or can't join ([reasons](https://purrnet.github.io/Cheetah/who-joins.html?engine=web)) |

A match starts when something starts it: `start: true` in `Simulation.load`'s options, for one of this page's own as it loads, or `Session.start()`, `Session.open()` or `Session.join(code)`. Until then, and after `Session.leave()`, the page is in no match.

`await Session.open()` and `await Session.join(code)` give `{ ok, reason, message, room }`. A match that can't be opened or joined
is `ok: false`, never an exception. Each `on...` returns a function that stops it.

Rooms go through PurrLay, PurrNet's relay. On the pages of `npm run dev`, and of a build published to a [temporary link](https://purrnet.github.io/Cheetah/share-link.html?engine=web) (`npm run share`), they work with nothing to sign up for. On any other site a page can't open or join rooms until you pass the public key of a free project from [purrnet.dev](https://purrnet.dev) (`LoadOptions.projectKey`). On a LAN, or with no internet, run `npx purr-relay` on one machine (it comes with `@purrnet/vite`) and load the game with the address it prints on every machine, `Simulation.load(game, { relay: "ws://192.168.1.20:5280", hosting: "player-hosted" })`: it only introduces the players, whose packets then go straight between them ([`@purrnet/vite`'s README](https://www.npmjs.com/package/@purrnet/vite#a-relay-on-this-machine-npx-purr-relay)). How many may join is `purr({ maxPlayers })` in `vite.config.ts`; the next player is refused with the reason `"full"`.

### Consensus rooms

By default rooms are Consensus rooms: no player hosts, so the match goes on when any of them leaves. With `hosting: "player-hosted"` the player who opens a match runs it for everyone, which a game needs that checks who joins or hides state from players. `"dedicated-server"` is for a game players join on your server, and `"single-player"` for one with no network: there, opening or joining a match says to change it.

```ts
const sim = await Simulation.load(game, { projectKey: "pk_pub_..." });
Session.open();          // a new match in a new room; Session.room has its code
Session.join(roomCode);  // join it, or take your seat back after a lost connection
```

- What you played alone before `Session.open()` isn't kept. Your match runs until the room lets you in. If it can't open, `Session.onDisconnected` hears `"denied"` with what to do.
- Up to 64 players, and up to 254 bytes in a player's `Input`.
- `region: "france"` picks where rooms open. By default, the region that answers first is used.
- A room runs the exact build it was opened with. A change you save waits until the page leaves the room.
- The project must know your build. `npm run dev` and `npm run build` register it: the first time, the dev server gives a link to sign in to purrnet.dev ([`@purrnet/vite`'s README](https://www.npmjs.com/package/@purrnet/vite#consensus-rooms)).
- Not for games with `Visibility`, `Chunks` or an authenticator, which need a host.

What each machine shows of the others: a player's own moves show at once, on their own screen. A joining machine
plays a little ahead of the host, which runs the match, by about half its ping and a margin, guessing the others'
moves from the last ones it heard and correcting a wrong guess smoothly. So on a joining machine the host's player
is where the host's screen will have it a moment later (moving straight; a turn shows there as soon as the host's
input arrives), and on the host's screen a joining player is that moment behind where their own screen has them.

`sim.status` says where this machine is, as of the last frame:

| Field | Meaning |
|---|---|
| `state` | `"offline"`, `"connecting"` or `"connected"` |
| `player` | This machine's player, from 1 (0 for none) |
| `room` | The code to join with, or `""` |
| `region` | Where the match's Consensus room is, like `"france"`, or `""` |
| `server` | True on the machine that runs the match |
| `ping` | Round trip to the server in milliseconds |
| `reason`, `message` | Why the last match ended (`"left"` if none did) |

## Returning players and level changes

Keep inventory and the current level in simulated state. For a level change within one match, advance the level there and let each view rebuild its scenery from that value. Changing a local scene alone cannot advance the other peers.

Release reservations and remove the departing player's private inventory on leave. A different account can get the same player number as soon as every slot has been used. Start a fresh record on join. Keep durable progress under a verified account in trusted storage. See [Who may join a match](https://purrnet.github.io/Cheetah/who-joins.html?engine=web).

## TypeScript subset rules in simulated methods

### Only directly in a marked method

`@simulate`, `@on(...)` and `@command` are the marked methods; a method without a mark is a helper.

| What | Where it works | Instead |
|---|---|---|
| `for (const x of Foo.findAll())` | In a simulated method or an instance or static helper it calls | For `Foo.findAll().length`, count in the loop or keep a counter field. Put any `await` outside the loop |
| `this.snap()`, `x.snap()` | Directly in a marked method (`PTS0002`) | Move the call out of the helper into the method that calls it, or send an event and snap in its `@on` method |
| `await Match.wait(s)`, `await Match.nextTick()` | In an `async` `@on(...)` method or an `async` helper | `@simulate` and `@command` can't be `async`: call an async helper from them |
| `View(() => ...)` | In a method of a simulated class | Page code calls the function directly |
| `isOwner` | Page code, including instance `@local` handlers | In simulated code compare owners: `this.owner === sender` |
| `spawn`, `destroy`, `send`, `findAll`, `giveOwnership`, field writes, `Match.*` | Simulated code only | The page sends a `@command` |
| `Session`, the DOM, `console`, the page's variables | The page only (`PTS0003`), but for `console.log` in a `@shouldPredict` method | `View(() => ...)`, `@on(...) @local` or `@view` |

### The rest

- Inside a `for (const x of Foo.findAll())` loop, reading `x.field` after writing it sees the updated value. For example, `x.count++; Coin.spawn({ value: x.count });` gives the coin the incremented count.
- Parameters are read-only: copy one into a `let` to change it (`let steer = input.steer;`).
- Share a literal constant such as `export const SPEED = 8;` with simulated methods and field initializers, in the same file or across imports. Page variables and DOM/Three.js calls belong in `View(() => ...)`, `@on(...) @local`, or `@view`.
- A module constant can be worked out of others: `const TICKS = 30;` and `export const TRANSIT_TICKS = 18 * TICKS;`, or `const TAU = Math.PI * 2;`.
- Simulated code can call functions of a module (`clamp(x, 0, 1)`, `Util.wrap(a)`), static methods of any class and methods of a constant object. The page can call them too, unless they change the match. A value that changes can't be a module's `let`: make it a `static` field of a `Simulated` class.
- Use booleans in conditions. Compare numbers and strings explicitly, for example `if (count !== 0)`. In simulated code, test a nullable entity reference with `if (this.plan !== null)`. In the pointer example, `if (ground)` checks whether the ray reached the ground. A raycast hit also supports a direct check, so `if (hit && controls.jump)` checks for a hit and a pressed jump button.
- On a `@command`, the caller supplies the required arguments, including any `Simulated` entity references. Validate those references in the match. The match supplies physics components, `PurrAnimator` and the sender. Mark these optional after the required arguments (`body?: Physics3D.Body`, then `sender?: Sender` **last**) so the page can omit them. Use `body!` and `sender!` in the method.
- With `const Delegate = defineEntity({ seat: Seat, ballot: Ballot })`, spawn with `Delegate.spawn({ seat: { index }, owner })` in the match. A `@simulate step(ballot: Ballot)` on `Seat` receives its sibling. A `@command` on `Seat` taking `ballot: Ballot` would let the caller choose the ballot. To act on the delegate's own ballot, put `@command @withOwnership cast(choice: i32)` on `Ballot` and call `entity.ballot.cast(choice)` for an entity from `sim.entities(Delegate)`.
- The page shares the match's TypeScript declarations. Vite and `tsc` can accept writes to simulated fields (including statics) and calls to `spawn`, `findAll` or `destroy`. These throw `PWB0015` when executed on the page. Read with `sim.entities(...)` and send commands for changes.
- On a visible entity, a hidden part's simulated fields read `undefined` on the receiving page even when declared as numbers. Read `const vote: number | undefined = entity.ballot.vote` each frame and test `vote !== undefined` so a visible zero still counts. Clear any previous display when hidden. The hosting player sees the full state.
- Use `i32` for integer counters/scores and `f32` (default `number`) for floats. A whole number into an `i32` comes from `Math.floor`, `ceil`, `round` or `trunc`, from another `i32`, or from a local whole by its code: `let lap = 0` counted up with `+= 1` or `++`, a `for` loop's counter, `let cell = Math.floor(x)`, so `4 + i` is whole with no type written. Anything else that may be a fraction is refused (`PTS0005`), with `Math.trunc(...)` or `let x: i32` as the fix. `NaN`, `Infinity`, and `undefined` are not allowed in simulation state. Use `noPlayer` (not `0`) as the default for `PlayerID` fields; omit `owner` (or pass `owner: noPlayer`) in `spawn(...)` for unowned entities.
- Use numeric `enum` or `const enum` declarations for discrete state, such as `enum ConvoyAlert { Green, Amber, Red }` and `alert: ConvoyAlert = ConvoyAlert.Green`. Members must have constant signed 32-bit integer values. Compare members of the same enum, store them in lists and maps, or watch the field with `@onChanged("alert")`.
- On a fresh checkout, run `npm run build` (or `npm run dev`) before `tsc --noEmit` so `@purrnet/vite` generates `src/game/game.d.ts`. If you include `vite.config.ts` in strict type checking, run `npm install -D @types/node`. If your tsconfig lists `compilerOptions.types`, include `"node"` alongside `"vite/client"`.

## API reference

### `Simulated`

A class that extends `Simulated` is a kind of entity. In simulated code:

| Member | What it is |
|---|---|
| `Foo.spawn({ ...fields, position?, rotation?, owner?, parent?, localPosition?, localRotation?, localScale?, inChunk? })` | Spawns one at the end of the tick; returns it |
| `Foo.findAll()` | Every entity of the class (and its subclasses), in a `for ... of` loop |
| `position`, `rotation` | World pose (`Vec3`, `Quat`); write them to move it |
| `localPosition`, `localRotation`, `localScale`, `parent`, `setParent(p, keepWorld = true)` | [Parenting](#parenting-and-local-coordinates) |
| `owner` | The owning player, or `noPlayer` |
| `alive` | False once destroyed |
| `send(Event, { ... })` | Sends it an event; its `@on(Event)` methods run at the end of the tick |
| `giveOwnership(player)`, `removeOwnership()` | At the end of the tick |
| `snap()` | Skips view smoothing this tick. Call directly in `@simulate`, `@on` or `@command` for a teleport or respawn |
| `destroy()` | At the end of the tick |

On the page, `sim.entities(Foo)` gives the live objects: their fields, `position`, `rotation`, `owner`, `isOwner` (this machine's player owns it), `alive`, and their `@command` methods to call. `sim.get(entity, Foo, "hp")` reads one field of any entity that has `Foo`, and `undefined` where it hasn't. A class's `static` fields are match state too, read on the page as `Foo.field`.

Marks: `@simulate`, `@shouldPredict`, `@on(Event)`, `@command`, `@withOwnership`, `@secret`, `@view`, `@local`, `@verified`, `@onChanged("field")`, `@before(...)`, `@after(...)`, `@position`, `@rotation` (smooth prediction corrections of a field in views).

### `Events`

Built-in events for `@on(Events.X)`:

| Event | When |
|---|---|
| `Events.Started` | The match started, before any player joined. Static only: `@on(Events.Started) static start()`. Build the world here |
| `Events.PlayerJoined` | A player joined (`e.player`). `e.rejoined`: they were in this match before. Usually static, to spawn their entity |
| `Events.PlayerLeft` | A player left (`e.player`) |
| `Events.EarlySpawned` | The entity spawned; others spawned with it may not be ready yet |
| `Events.Spawned` | The entity spawned, after `EarlySpawned` ran on everything spawned with it |
| `Events.Destroyed` | The entity is being destroyed |
| `Events.Shown`, `Events.Hidden` | This machine started or stopped showing the entity (spawn, late join, rollback). With `@local` |

Your own events extend `MatchEvent`: their fields are the values (`attacker: PlayerID = noPlayer`).

### `Match`

Simulated code only. `Match.deltaTime` (this tick's length in seconds, scaled by `timeScale`), `Match.fixedDeltaTime` (unscaled), `Match.time` (seconds since the match started, scaled), `Match.fixedTime`, `Match.unscaledDeltaTime`, `Match.unscaledTime`, `Match.timeScale` (0 pauses, 1 is normal: [The match clock](https://purrnet.github.io/Cheetah/time-scale.html?engine=web)), `Match.tick` (from 0), `Match.dt` and `Match.t` (short for the tick's length and the match's time), `Match.send(Event, { ... })`, `await Match.wait(seconds)`, `await Match.nextTick()`.

### `Vec2`, `Vec3`, `Quat`

Immutable: each operation returns a new value. In simulated code they're the match's deterministic math.

| Type | Members |
|---|---|
| `Vec2` | `new Vec2(x, y)`, `Vec2.zero`, `Vec2.one`; `x`, `y`; `add`, `sub`, `mul` (per component), `scale(s)`, `div(s)`, `neg`, `dot`, `length`, `lengthSq`, `distance`, `normalized` (zero for a zero vector), `lerp(to, t)`, `equals` |
| `Vec3` | `new Vec3(x, y, z)`, `Vec3.zero`, `one`, `up`, `down`, `right`, `left`, `forward` (+z), `back`; `x`, `y`, `z`; the same as `Vec2` plus `cross` and `moveTowards(to, step)` |
| `Quat` | `new Quat(x, y, z, w)`, `Quat.identity`, `Quat.axisAngle(axis, radians)`, `Quat.euler(x, y, z)` (radians, Unity's order), `Quat.lookRotation(forward, up = Vec3.up)`; `mul(q)` (applies `q`, then this), `rotate(v)`, `inverse`, `forward()`, `equals` |

`number` is `f32`; `i32` is a whole number. `Math.*` in simulated code is the match's deterministic math, and `Math.random()` its deterministic random.

`@purrnet/three` copies 3D positions and rotations directly. Positive yaw around +Y turns
`Vec3.forward` (+Z) toward +X. With +Y up, +X appears on the right when the camera looks
along −Z and on the left when it looks along +Z.

### `Simulation` and `LoadOptions`

`await Simulation.load(game, options)` boots the game (use `@purrnet/three`'s `Simulation`, which adds `scene` and models). Options:

| Option | Meaning |
|---|---|
| `start` | `true` starts a match of this page's own as it loads. Default: the page is in no match until it calls `Session` |
| `canvas` | The element the game is played on (`renderer.domElement`): the mouse, touches and screen size are measured on it. Default: the window |
| `camera` | The camera the page draws with. Every input carries it, for `PlayerCamera.of` and for replays seen through the player's eyes, and `devices.camera` asks it in an input's `sample` ([Aiming with the pointer](#aiming-with-the-pointer)). Only a page that draws the game itself needs it: `@purrnet/three` and the other renderers' packages hear theirs |
| `relay` | Address of another relay to use instead of PurrLay |
| `projectKey` | The PurrNet project's public key, for rooms on PurrLay. Without it, rooms work on the dev server's pages and on a [temporary link](https://purrnet.github.io/Cheetah/share-link.html?engine=web) only |
| `hosting` | `"consensus"` (default), a room no player hosts ([Consensus rooms](#consensus-rooms)), `"player-hosted"`, `"dedicated-server"` or `"single-player"` |
| `region` | Where a Consensus room opens, like `"france"`. Default: the region that answers first |
| `changesOnly` | Set to `true` to [send fewer inputs](docs/network.md#sending-fewer-inputs) in Consensus, Player Hosted and Dedicated Server matches. Default is `false` |
| `lateJoiners`, `lateJoinLimit` | How this page joins a Consensus match under way, over the game's own setting ([Late joiners](https://purrnet.github.io/Cheetah/consensus.html?engine=web#late-joiners)): `"checked"` with a limit in seconds, `"always-checked"` or `"never-checked"` |
| `correctionSmoothing` | How softly objects move to their right place after a wrong prediction: `1` (default) adapts to the player's ping, `2` takes twice as long, `0` jumps at once. Only what this page shows |
| `desyncCheck` | Runs every tick twice and reports fields that differ as errors in the console, to find nondeterministic code |
| `consoleKey` | The key that opens the [dev console](https://purrnet.github.io/Cheetah/dev.html?engine=web), as `KeyboardEvent.code` names it, like `"F10"`. `null` for no key. Default: `"Backquote"` |
| `timeTravel` | `{ keepSeconds }`: keeps recent ticks for `pause()`, `showTick(...)`, `recording()` |
| `checkpoint` | Bytes from `sim.saveCheckpoint()` to start from |
| `print`, `printErr` | Where the game's prints and errors go. Default: `console.log`, `console.error` |

The simulation, on the page:

| Member | What it does |
|---|---|
| `frame()` | Reads the devices, runs the ticks that are due and updates what's shown. Call it once per frame, before drawing |
| `entities(Foo)` | The live objects of a simulated class or `defineEntity`, as of the last frame |
| `get(entity, Foo, "hp")` | One field of `Foo` on `entity`, `undefined` where it has no `Foo`. `get(entity, Foo)` gives all of them, in an object made at each call |
| `camera(camera)` | Names the camera the page draws with from the next frame on, as the `camera` option; call it again to switch |
| `status` | The session ([above](#multiplayer-sessions)) |
| `correctionSmoothing` | As the option: read it, or set it while running |
| `lateJoiners`, `lateJoinLimit` | As the options: read them, or set them for the next join |
| `setDesyncCheck(on)`, `setTimeTravel(keepSeconds)` | As the options, while running |
| `pause()`, `resume()`, `step()`, `showTick(tick)`, `continueFromHere()`, `travel` | Time travel |
| `recording()`, `replay(bytes)`, `endReplay()` | A `.purrrec` recording |
| `saveCheckpoint()`, `loadCheckpoint(bytes)` | Save and restore the match |
| `close()` | Stops the game; the page can load another |

## Async coroutines, ordering, behavior trees & collections

- **Async coroutines**: mark `@on(...)` handlers or helper methods `async` and `await Match.wait(seconds)` or `await Match.nextTick()` (deterministic, rolled back, and paused when `Match.timeScale === 0`).
- **Standalone systems & execution ordering**. A parameterless `@simulate static tick()` runs once each tick, even with no instances of its class. With component parameters it runs once per matching entity. Use `@before(Stages.Physics)`, `@after(Stages.Physics)`, `@before(OtherClass)`, or `@after(OtherClass)` to order it.
  Within `Ferry`, use `@after(() => Ferry.voyage)` for a static method and `@after(() => Ferry.prototype.sail)` for an instance method.
- **Behavior trees (`BehaviorTree`)**: declare `static readonly brain = BehaviorTree.selector<Guard>(g => g.stunned(), g => g.chase(), g => g.patrol())` and call `Guard.brain.run(this)` in `@simulate` (works on both `Guard.spawn(...)` and `defineEntity({ guard: Guard, ... })`). Note that `selector` and `sequence` resume a `BehaviorStatus.Running` leaf directly on the next tick without re-checking higher-priority branches. Return `BehaviorStatus.Success` from per-tick priority leaves (or call `Guard.brain.reset(this)` on interrupts). Populate perception fields in `@simulate` before `brain.run(this)` if leaves need `findAll()` results.
- **`Map<K, V>` and `Set<K>`**: keys may be `i32`, numeric enums, `string`, `PlayerID`, or entity references. Use `map.get(key) ?? fallback` for lookups, `map.set(k, v)`, `map.has(k)`, `map.delete(k)`, `map.clear()`, `map.size`, and `set.add(k)`, `set.has(k)`, `set.delete(k)`, `set.clear()`, `set.size`. On the page, they deserialize into standard JavaScript `Map` and `Set` instances.

## Deterministic random & math

- **`Math.random()`** inside simulated code (`@simulate`, `@on`, `@command`) is automatically lowered to Purr's deterministic, rollback-safe PRNG, identical across all machines and replays.
- Standard `Math.*` functions (`abs`, `min`, `max`, `floor`, `ceil`, `round`, `sqrt`, `sin`, `cos`, `tan`, `atan2`, `pow`, `sign`, `clz32`, etc.) are lowered to Purr's deterministic cross-platform math.

## Inheritance, entity references, strings & collections

- **Simulated inheritance**: use `export abstract class Pickup extends Simulated` with concrete subclasses (`export class Coin extends Pickup`). `Pickup.findAll()` and `sim.entities(Pickup)` return all active subclass instances (`item instanceof Coin`). Prefer `abstract class` for base classes that are never spawned directly.
- **Nullable entity references**: declare `carrier: Player | null = null` and check `if (this.carrier && this.carrier.alive)`.
- **Static simulated fields**: `static eventLog: string[] = []` on a `Simulated` class lives in match state (rolled back & hashed) and can be read directly on the page through the class: `MatchState.eventLog` for `class MatchState extends Simulated`.
- **Supported list & string methods**:
  - Lists (`T[]`): `.length`, `[i]`, `push`, `pop`, `shift`, `splice(i, 1)`, `splice(i, 0, x)`, `sort((a, b) => ...)`, `includes`, `indexOf`, `slice()`, `for ... of`, and `list.length = 0`.
  - Strings (`string`): `.length`, `includes`, `startsWith`, `endsWith`, `indexOf`, `slice`, `charAt`, `trim`, `replaceAll`, `<` / `<=` / `>` / `>=`, `+`, and template literals.
- **3D Character Controller, Joints, Procedural Mesh Colliders, Lag Compensation & Endless Chunks**:
  - Use `new Physics3D.CharacterController({ ... })` inside `defineEntity(...)` (`controller.move(delta)`, `controller.simpleMove(speed)`, `controller.isGrounded`, `controller.velocity`, `controller.collisionFlags`).
  - Drive a car by its pedals with `new Physics3D.Car({ topSpeed, drive: "all" })` beside its Body and its `Physics3D.WheelCollider`s (`car.throttle`, `car.steer`, `car.brake`, `car.handbrake`, `car.speed`).
  - Create deterministic 3D joints in simulated code with `Physics3D.hingeJoint(bodyA, bodyB, { ... })` (and `fixedJoint`, `ballJoint`, `sliderJoint`).
  - Layer-masked shape overlaps: `Physics3D.overlap(new Physics3D.SphereCollider({ radius }), origin, { mask })` (`BodyOptions` sets `layer` & `mask`; `QueryOptions` / `OverlapOptions` filter by `category` & `mask`).
  - Lag compensation (physics rewind): set `purr({ maxRewind: 0.5 })` in `vite.config.ts`, mark target bodies with `new Physics3D.Body({ ..., rewind: true })` (or `Physics2D.Body`), and pass `{ rewind: true }` to `Physics3D.raycast` / `cast` / `overlap` (or `Physics2D.*`) from an owned entity's `@simulate` / `@command`.
  - Build deterministic meshes with `const m = new Geometry.Mesh(); m.addBox(...); m.addGrid(cellsX, cellsZ, size, heights); m.weld(0.001); m.recalculateNormals();` and update static colliders via `PurrMeshCollider.set(this, m)` or `PurrMeshCollider.set(this, verts, indices)`.
  - Stream endless worlds with `Chunks.size`, `Chunks.linger`, `Chunks.setViewer(player, e.player, new Int3(1, 0, 1))` (works on both `Transform` entities and physics/CharacterController entities), `@on(Chunks.Loading)` / `@on(Chunks.Unloading)`, and `MyEntity.spawn({ position, inChunk: chunk })` (or `Chunks.attach(e, chunk)`, which scopes network visibility only; destroy chunk entities explicitly inside `@on(Chunks.Unloading)` to despawn them). Note: when `Chunks` (state hiding) is active, avoid `View(() => ...)` inside `@command` (commands run on the server alone); queue state changes to `@simulate` or watch a synced counter in `@view` instead.
  - **Direct State Hiding (`Visibility`, `Audience`, `VisibilityGroup`)**: hide individual `Simulated` classes or whole entities per player (`Audience.all`, `Audience.none`, `Audience.only(this.owner)`, `Audience.from(players)`, `aud.add(p)` / `remove(p)` / `contains(p)`). Initialize fields cleanly under strict TypeScript with `Audience.none`, `VisibilityGroup.none`, `new Navigation.NavMesh()`, and `PathStatus.Invalid`. Manage shared groups with `Visibility.createGroup(aud)` / `Visibility.set(group, aud)` / `Visibility.destroyGroup(group)`, attach entity visibility with `Visibility.setGroup(this, group)`, or hide one simulated component with `Visibility.setComponent(this, SecretState, Audience.only(this.owner))` / `Visibility.resetComponent(this, SecretState)`. Note: `Audience` is a value type (after mutating a copied local `const aud = State.aud; aud.add(p);`, assign it back `State.aud = aud;`), and listen-server hosts see the full authoritative world locally while remote clients and dedicated-server clients receive wire-filtered streams (`@on(Events.Shown) @local` / `@on(Events.Hidden) @local`).
  - **Deterministic Navigation (`Navigation.NavMesh`, `PathStatus`)**: build walkable triangle meshes (`const nav = new Navigation.NavMesh()` or `Navigation.NavMesh.fromMesh(geoMesh)`, populate `vertices`/`indices`/`areas`/`costs` and call `nav.build()`), then query deterministic A* + funnel paths (`const path = nav.findPath(from, to, mask?)` -> `path.status === PathStatus.Complete`, `path.corners`), surface raycasts (`const ray = nav.raycast(from, to, mask?)` -> `ray.hit`, `ray.point`), and nearest walkable points (`const near = nav.nearest(pos, mask?)` -> `near.found`, `near.triangle`, `near.point`). Note: `findPath` snaps `to` via `nearest(to, mask)` before A*, so `PathStatus.Partial` is returned when `to` lies in an allowed area separated from `from` by an excluded barrier.

  - Define animation parameters in `params` and put each layer's states and transitions in `layers`. Pass the controller to `new PurrAnimator({ controller })`. In simulated code, use `anim.setFloat("speed", speed)` and `anim.setTrigger("jump")`. Read the base layer with `anim.getCurrentStateInfo()` or pass a layer index to `anim.getCurrentStateInfo(layer)`. Clip events can trigger `@on(MyEvent)`, and `@purrnet/three` applies sampled poses to named bones.

    ```ts
    const controller = AnimatorController.define({
      clips: "./rig.glb",
      params: { speed: "float", jump: "trigger" },
      layers: [{
        initial: "Idle",
        states: { Idle: { clip: "Idle", loop: true }, Jump: { clip: "Jump" } },
        transitions: [
          { from: "Idle", to: "Jump", when: ["jump"] },
          { from: "Jump", to: "Idle", exitTime: 1 },
        ],
      }],
    });
    ```

  - Save and restore with `sim.saveCheckpoint()` and `sim.loadCheckpoint(bytes)`. Use `sim.recording()`, `sim.replay(bytes)`, and `sim.endReplay()` for replay. Call `sim.resume()` after ending replay to continue live ticks.
  - With `Simulation` from `@purrnet/three`, enable live determinism checks and keep recent ticks with `const sim = await Simulation.load(game, { scene, canvas, start: true, desyncCheck: true, timeTravel: { keepSeconds: 3 } })`. Live checks report mismatches as errors in the console. Only replay increments `sim.travel.checked` as it compares ticks against recorded hashes.
  - Send events via `target.send(MyEvent, { ... })` (targeted to an entity) or `Match.send(GlobalEvent, { ... })` (match-wide); use distinct `MatchEvent` classes for targeted vs. global sends whenever an instance `@on(Ev)` handler exists.
  - Note: continuous numeric/vector fields (`f32`, `Vec2`, `Vec3`, `Quat`) on `Simulated` classes are render-interpolated between simulation ticks when read on the page; call `this.snap()` (or `entity.snap()`) directly in `@simulate`, `@on` or `@command` when teleporting so views jump immediately without sliding, and use `i32`/`boolean` flags, `@on` / `Events`, `@onChanged("field")` (`@local` / `@verified`), or `View(() => ...)` for discrete transitions.
  - **Animator 1D Blend Spaces**: in `AnimatorController.define(...)`, pass `blend1D: { parameter: "speed", children: [{ clip: "Idle", threshold: 0 }, { clip: "Run", threshold: 1 }] }` on a state instead of `clip` to blend linearly between clips by a float parameter.
  - **HMR & Vite builds**: editing simulated TypeScript hot-reloads WASM in place (preserving instance & static state and binding newly-added fields) and dispatches `window` event `"purr:reloaded"` (`detail: { typesHash, restored }`). For `vite build` with top-level `await`, set `build: { target: "esnext" }` in `vite.config.ts` or wrap startup in an `async function main()`.

## Physics (`Physics2D` / `Physics3D` & `defineEntity`)

Attach deterministic Box2D (`Physics2D`) or Box3D (`Physics3D`) bodies and colliders using `defineEntity(...)`. Pass any component of the entity (such as `body: Physics2D.Body`) as a parameter to `@simulate`, `@on`, or `@command` methods on its `Simulated` class:

```ts
import { Physics2D, Simulated, Vec2, defineEntity, simulate, type f32 } from "@purrnet/cheetah";

export class Player extends Simulated {
  bodyPos = Vec2.zero;

  @simulate step(controls: Controls, body: Physics2D.Body) {
    body.velocity = new Vec2(controls.move.x * 6, body.velocity.y);
    const hit = Physics2D.raycast(body.position, body.position.add(new Vec2(0, -0.7)), { ignore: this });
    if (hit && controls.jump) body.impulse = new Vec2(0, 12);
    this.bodyPos = body.position; // mirror if other entities read carrier.bodyPos
  }
}

export const PlayerEntity = defineEntity({
  player: Player,
  body: new Physics2D.Body({ type: "dynamic", fixedRotation: true }),
  box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 1.2) }), // full width & height (not half-extents)
});
```

- `BoxCollider` `size` is **full width & height** (or full width/height/depth in 3D, not half-extents).
- **Wheels**: `frontLeft: new Physics3D.WheelCollider({ center, radius, mesh: "WheelFL" })` beside a `Physics3D.Body` is a wheel of the car, with Unity's members in camelCase. A method asks for it by that name: `drive(frontLeft: Physics3D.WheelCollider) { frontLeft.motorTorque = 1500; }`. `wheel.groundHit()` is what it stands on, or `null` in the air. `@purrnet/three` moves the model's object named by `mesh`. See `docs/cars.md`.
- **A second collider of a kind** is asked for by its name too: with `box` and `top` both a `Physics3D.BoxCollider`, `@simulate step(top: Physics3D.BoxCollider)` is handed the `top`.
- **Breakable 3D joints**: pass `breakForce` / `breakTorque` to `Physics3D.fixedJoint`, `hingeJoint`, `distanceJoint`, etc. and handle `@on(Physics3D.JointBroke)` on the connected simulated class.
- **Host migration & dedicated servers**: pass `hostMigration: true` to `purr({ tickRate: 60, hostMigration: true })` (and `buildDedicatedServer`) for PurrLay room handover when the host leaves (mutually exclusive with `Visibility` / `Chunks` state hiding. Use a dedicated server for matches that hide state); `@purrnet/vite` automatically sets `Cross-Origin-Opener-Policy` / `Cross-Origin-Embedder-Policy` headers on `vite dev` and `vite preview` for threaded WASM. To join a dedicated server from multiple web clients, client 1 calls `Session.join(`${serverCode}/0`)` to allocate a match, reads `sim.status.room` (`"${serverCode}/${matchId}"`), and client 2 calls `Session.join(matchRoom)`.
- Raycast signatures: both `Physics2D.raycast(from, to, opts?)` and `Physics3D.raycast(from, to, opts?)` cast from start point `from` to end point `to`.
- Spawn with `PlayerEntity.spawn({ body: { position: new Vec2(0, 2) }, owner: e.player })`.
- Render with `sim.models(PlayerEntity, (e) => ...)` in `@purrnet/three`, and read via `sim.entities(PlayerEntity)` or `sim.entities(Player)`.
- See `dist/physics2d.d.ts` and `dist/physics3d.d.ts` for full body, collider, joint, raycast, and world-gravity APIs.
