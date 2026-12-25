<!-- Written by the framework's docs tool from its shared page workers.md: edit that page and write it again, not this file. -->

# Long work on another thread

Building a chunk's mesh or a large level can take longer than a frame. Put that work in a `@worker` method and it runs on
another thread. Calling it starts it, and `await` gives you what it made. You can use it in a menu, an editor tool,
or a view. You don’t need a running match.

**Build the game first.** A worker needs its compiled code, even in the editor. If the code is missing or the
arguments have changed, rebuild the Cheetah game. The call won’t run the original method on the caller’s thread.

The worker gets a copy of the inputs when you call it. You can immediately reuse your array. To keep the worker’s
changes, return the array and use the result of `await`. A call started before a match can finish after the match
starts. On the web, enable cross-origin isolation so the browser can start WebAssembly threads.

```ts
import { local, Simulated, Vec3, view, worker, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { showMesh } from "./mesh.js";

// A struct is a type of fields
export type ChunkInput = { seed: i32; size: i32 };
export type ChunkMesh = { vertices: Vec3[]; triangles: i32[] };

export class Chunk extends Simulated {
    seed: i32 = 1;
    @local built: i32 = 0;

    // Another thread. It only has what you pass it
    @worker static async buildMesh(input: ChunkInput): Promise<ChunkMesh> {
        const mesh: ChunkMesh = { vertices: [], triangles: [] };
        for (let z: i32 = 0; z < input.size; z++) {
            for (let x: i32 = 0; x < input.size; x++) {
                mesh.vertices.push(new Vec3(x, Math.sin(input.seed + x * 0.1) * Math.cos(z * 0.1) * 4, z));
                mesh.triangles.push(z * input.size + x);
            }
        }
        return mesh;
    }

    // This machine's code. A view that waits isn't called again until it is done
    @view async show(model: Object3D) {
        if (this.built === this.seed) return;
        const from = this.seed;
        const made = await Chunk.buildMesh({ seed: from, size: 32 });

        // Back on the page's thread, so the page's objects work again
        showMesh(model, made.vertices, made.triangles);
        this.built = from;
    }
}
```

## What to know

- **The worker gets copies.** Changing a list after you pass it doesn't affect the worker. Large lists take time to
  copy, so pass only what it needs.
- **A worker is written like simulated code.** It can't use the page's objects (a Three.js model, a sound, the DOM), the match, the clock, random numbers
  or fields that change. Read what you need first and pass it in. Math, vectors and logging are fine. The error names
  the line.
- **A worker returns what it made**, and only that comes back.
- **What a worker and the match both need** goes in a plain helper both call. A worker itself is only awaited.
- **If the game is built again while a worker runs**, the new build starts it again with the same values, and the
  `await` goes on with its result.

- **A worker takes and returns values**: numbers, booleans, strings, enums, `Vec2`, `Vec3`, `Int3`, `Quat`,
  `PlayerID`, structs, and arrays, `Map`s and `Set`s of them. A struct is a type of fields:
  `type ChunkInput = { seed: i32; size: i32 }`, and a plain object on the page.
- **A worker is `static async` and says what it returns**: `Promise<ChunkMesh>`.
- **Before `Simulation.load(game)`** the first call loads the compiled program. A missing worker rejects the Promise (`PWB0018`).
- **A view goes on after its `await` even if its object is gone by then.** Check `this.alive` before showing.

## Where you can await one

- A `@view` method.
- A method marked `@on(T) @local`, once for each event this machine hears.
- Your own code outside the match: a button, a menu, a tool.

Simulated code can't start one, because each machine would finish at a different time. For a level that must be the
same for everyone, build it in simulated code from the match's seed ([Procedural geometry](geometry.md)).

A `@view` that waits is marked `async`. The page's own code awaits a worker like any promise:

```ts
button.onclick = async () => {
    const made = await Chunk.buildMesh({ seed: 7, size: 32 });
    showMesh(preview, made.vertices, made.triangles);
};
```

## Priority and stopping

```ts
@worker({ priority: "background" })                         // every call of this worker, unless one says its own
static async countTrees(seed: i32): Promise<i32> { ... }

const task = Workers.start(Chunk.buildMesh, { priority: "urgent" }, input);   // a task for this call
task.cancel();                                              // one that waits never starts; one that runs stops soon
const made = await task;                                    // a task is awaited like a promise
```

Urgent work starts before normal work, and background work last. What awaits a cancelled task never goes on.

The plain call, `await Chunk.buildMesh(input)`, is unchanged; `Workers.start` is for a call you want to hurry or
stop. `task.setPriority("urgent")` moves one that still waits for a thread. A `@view` that awaited a cancelled task
is called again.
