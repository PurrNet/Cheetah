<!-- Written by the framework's docs tool from its shared page getting-started.md: edit that page and write it again, not this file. -->

# Your first game

A cube for each player, moved with the arrow keys, played by two people. It takes two scripts and about ten minutes.
Every page is listed in [index.md](index.md).

You need [Node.js](https://nodejs.org) 24.22.1 or newer.

## 1. Install

```
npm create purr my-game
cd my-game
npm install
npm run dev
```

That makes a Vite project with Three.js and a small game in it, and plays it. To draw with
something else, end the first line with `-- --renderer r3f` (React Three Fiber), `-- --renderer babylon`
(Babylon.js) or `-- --renderer pixi3d` (PixiJS 3D), or for a 2D game `-- --renderer pixi` (PixiJS) or `-- --renderer phaser` (Phaser). This page writes a
game of its own in its place: delete `src/runner.ts` and `src/controls.ts`, and keep `npm run dev` running. It builds the game each time
you save, and shows a mistake over the page at its line. To add the game to a Vite project you have, see
[upgrade.md](upgrade.md).

The first build downloads `purr`, the program that builds your game, at the version that fits (about 70 MB).
The build waits until it is there.

## 2. Write a simulated script

A player who moves with the arrow keys.

Save it as `src/mover.ts`:

```ts
import { Input, Match, simulate, Simulated, Vec2, Vec3, type Devices } from "@purrnet/cheetah";

// What a player presses, read on their machine each tick and sent to the match
export class Controls extends Input {
    move = Vec2.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.rightArrow.pressed ? 1 : 0) - (k.leftArrow.pressed ? 1 : 0),
            (k.upArrow.pressed ? 1 : 0) - (k.downArrow.pressed ? 1 : 0));
    }
}

export class Mover extends Simulated {
    speed = 5;

    // Once a tick, on every machine, with the input of the player who owns this object
    @simulate move(controls: Controls) {
        const input = new Vec3(controls.move.x, 0, -controls.move.y);
        if (input.lengthSq() > 0) this.position = this.position.add(input.normalized().scale(this.speed * Match.deltaTime));
    }
}
```

A class that extends `Simulated` is part of the match. The server is in charge of it, your own moves show at once, and every
machine ends up with the same result.

Something has to make a player for each person who joins.

Save it as `src/spawner.ts`:

```ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Mover } from "./mover.js";

export class Spawner extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const mover of Mover.findAll())
            if (mover.owner === e.player) return;   // They came back, and still have theirs

        Mover.spawn({ position: new Vec3(Spawner.joined * 2, 0, 0), owner: e.player });   // Their input moves it
        Spawner.joined += 1;
    }
}
```

Fields are the match's state. They are the same on every machine, rolled back with the match and checked each tick.

A page has no scene to put a spawner in, so the match hears the join in a `static` method: one for the whole match,
whatever entities there are. Its `static` field is the match's too.

## 3. Draw it

The page draws the match with Three.js: a model for each `Mover`, moved by the match each frame. Replace
`src/main.ts` with:

```ts
import * as THREE from "three";
import { Simulation } from "@purrnet/three";
import { game } from "./game/game.js";   // written by the build
import { Mover } from "./mover.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(canvas.clientWidth, canvas.clientHeight, false);
const scene = new THREE.Scene();
scene.add(new THREE.HemisphereLight("#ffffff", "#334455", 3));
const camera = new THREE.PerspectiveCamera(50, canvas.clientWidth / canvas.clientHeight, 0.1, 100);
camera.position.set(0, 8, 8);
camera.lookAt(0, 0, 0);

// Starts a match on this page, as its host. Without `start`, the page is in no match until it calls Session
const sim = await Simulation.load(game, { scene, canvas, start: true });

// A model for each Mover, yours in another colour
const box = new THREE.BoxGeometry();
sim.models(Mover, (mover) => new THREE.Mesh(box, new THREE.MeshStandardMaterial({ color: mover.isOwner ? "#f2a33a" : "#6aa7e8" })));

renderer.setAnimationLoop(() => {
    sim.frame();
    renderer.render(scene, camera);
});
```

The page reads the match and changes nothing of it: it isn't simulated code, so it runs on this machine alone.

## 4. Press Play

Open the address `npm run dev` printed (`http://localhost:5173`). Your cube is in the middle and the arrow keys move
it. You are playing a match alone, as its host.

## 5. Play with someone

Save this as `src/menu.ts`, and add `import "./menu.js";` at the top of `src/main.ts`:

```ts
import { Session } from "@purrnet/cheetah";

const menu = document.createElement("div");
menu.style.cssText = "position: fixed; top: 12px; left: 12px";
const line = document.createElement("div");
const code = document.createElement("input");
code.placeholder = "Room code";
menu.append(line, code, button("Host", () => Session.open()), button("Join", () => Session.join(code.value.trim())));
document.body.append(menu);
Session.onDisconnected(({ reason, message }) => {
    line.textContent = message || (reason === "server-left" ? "The host left." : "Disconnected: " + reason);
});
Session.onRoomChanged(room => { if (room !== "") line.textContent = "Room: " + room; });

function button(text: string, pressed: () => void): HTMLButtonElement {
    const b = document.createElement("button");
    b.textContent = text;
    b.addEventListener("click", () => { pressed(); b.blur(); });   // The arrow keys stay the cube's
    return b;
}
```

It isn't simulated code, so it isn't part of the match: it runs on this machine alone. To know how a join went, you can also
await it: [Know how a join went](network.md#know-how-a-join-went).

1. Open the page in a second browser window. Each plays its own match.
2. In one, press **Host**. After a moment it shows a room code.
3. In the other, type the code and press **Join**. Both windows now show two cubes.

The same works between two computers anywhere: the room is on PurrNet's relay, so nobody opens a port. Both machines
need the same build of the game. A Join from another is refused with a sentence that says so.

**To play with friends now, share a link.** Publish a web build with one command, no account needed:
[A link anyone can play](share-link.md). Adding `?join=` and a room's code to the link puts whoever opens it in that room.

**Before you release the page**, give `Simulation.load` your free PurrNet project's key
([Link your PurrNet project](link-project.md)). Rooms without one
work on the dev server's pages and in a temporary link only. [Where a match is played](network.md) has the rest.

## Before you write more

- **Simulated code changes only the match.** What only this machine shows (an animation, a sound, particles, UI) goes
  in a `@view` method, which runs every frame, or once from inside a simulated method
  ([What only this machine shows](views.md)).
- **A `@local` field is this machine's own.** It isn't sent, rolled back or checked. Every other field is the
  match's ([Simulated scripts](scripts.md)).
- **Plain scripts read the match and change nothing of it.** A HUD reads a simulated object's public fields as this
  frame shows them; to change something it sends a command ([Commands](commands.md)).
- **A new entity's values go in `spawn`.** `Mover.spawn({ position, owner })` sets them as it is made
  ([Spawning](spawning.md)).
- **Errors say what to write.** A line simulated code can't run is refused with the fix, at its line.

## Next steps

- [Making your scripts simulated](porting.md): bring a game you already have.
- [Simulated scripts](scripts.md): what a simulated script may hold and do.
- [Physics](physics.md) and [2D physics](physics2d.md): bodies that fall and collide.
- [A whole small game](shooter.md): players, shots, hits, a score, a HUD and effects.
